//! The Rhai half of src/api/rhai.c: the engine, the cart's variables and its
//! files. The console comes in as a table of C functions (`Host`), so nothing
//! here knows its structs, and rhai.c knows nothing of Rhai's values.

#![allow(deprecated)] // what Rhai calls so is "may change": the version is fixed

mod vector;

use rhai::module_resolvers::ModuleResolver;
use rhai::{
    Array, CallFnOptions, Dynamic, Engine, EvalAltResult, EvalContext, FnPtr, FuncRegistration, ImmutableString,
    Module, NativeCallContext, Position, RhaiFunc, Scope, Shared, Stmt, Token, AST, FLOAT, INT,
};
use std::any::TypeId;
use std::cell::{Cell, RefCell};
use std::collections::{HashMap, HashSet};
use std::ffi::{c_char, c_void, CStr, CString};
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::ptr::null;
use std::rc::Rc;
use vector::{Batch, Vector};

type Failure = Box<EvalAltResult>;

/// What a `Value` holds, `rhai_kind` in rhai.c.
#[repr(i32)]
#[derive(Clone, Copy, PartialEq, Eq)]
#[allow(dead_code)]
pub enum Kind {
    Nil,
    Bool,
    Int,
    Float,
    Text,
    List,
    Vector,
    Function,
}

/// A value on its way between Rhai and C, `rhai_value` in rhai.c. What it
/// points at is borrowed until the call it goes with returns.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Value {
    kind: Kind,
    count: i32,          // of a list C gives
    int: i64,            // of a bool, a whole number and a number
    float: f64,          // the same ones
    text: *const c_char, // of a text
    list: *const Value,  // C's own list
    item: *const c_void, // a list or a function of Rhai
    batch: Batch,        // of a vector
}

impl Value {
    const NIL: Value = Value {
        kind: Kind::Nil,
        count: 0,
        int: 0,
        float: 0.0,
        text: null(),
        list: null(),
        item: null(),
        batch: Batch { offset: 0, count: 0, dim: 0 },
    };
}

/// A call of a console's function, `rhai_call` in rhai.c.
#[repr(C)]
pub struct Call {
    argc: i32,
    args: *const Value,
    ret: Value,
    error: *const c_char, // why it failed; a text of C's own
    context: *const c_void,
}

/// A console's function: `points` is how many x and y pairs may come as one
/// vector, and `texts` has a bit for each argument that is wanted as text.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Function {
    name: *const c_char,
    min: i32,
    max: i32,
    points: i32,
    texts: u32,
}

/// What Rhai asks of the console.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Host {
    data: *mut c_void,
    functions: *const Function,
    count: i32,
    clocked: bool, // progress is wanted

    call: extern "C" fn(data: *mut c_void, index: i32, call: *mut Call) -> bool,
    /// The operations done since the last time; true ends the script.
    progress: extern "C" fn(data: *mut c_void, operations: u64) -> bool,
    /// The bytes of the C stack after an address of it.
    stack: extern "C" fn(data: *mut c_void, address: usize) -> usize,
    trace: extern "C" fn(data: *mut c_void, text: *const c_char),
    /// The code of a file of the cart written in Rhai, or NULL.
    script: extern "C" fn(data: *mut c_void, name: *const c_char) -> *const c_char,
    /// The text of any file of the cart, or NULL.
    read: extern "C" fn(data: *mut c_void, name: *const c_char, size: *mut i32) -> *const c_char,
    /// The functions of a file in another language, one name a line, or NULL
    /// with the reason in error.
    foreign: extern "C" fn(data: *mut c_void, name: *const c_char, error: *mut *const c_char) -> *const c_char,
    foreign_call: extern "C" fn(data: *mut c_void, file: *const c_char, name: *const c_char, call: *mut Call) -> bool,

    vector_new: extern "C" fn(data: *mut c_void, count: i32, dim: i32, batch: *mut Batch) -> bool,
    vector_free: extern "C" fn(data: *mut c_void, batch: *const Batch),
    vector_data: extern "C" fn(data: *mut c_void, batch: *const Batch) -> *mut f32,
    vector_run: extern "C" fn(
        data: *mut c_void,
        what: i32,
        op: i32,
        dst: *const Batch,
        a: *const Batch,
        b: *const Batch,
        k: f32,
    ) -> bool,
}

/// How a call of the cart's function went.
#[repr(i32)]
pub enum Outcome {
    Missing,
    Done,
    Failed,
}

// Rhai runs a function with only its own variables in sight. A cart's are
// here as shared values, by the file they are of, and on_var finds them from
// any of its functions, to read and to change.
type Variables = HashMap<ImmutableString, Dynamic>;

struct State {
    host: Rc<Host>,
    main: RefCell<Variables>,
    files: RefCell<HashMap<ImmutableString, Variables>>,
    modules: RefCell<HashMap<ImmutableString, Shared<Module>>>,
    loading: RefCell<Vec<ImmutableString>>,
    operations: Operations,
    failure: RefCell<Option<Failure>>, // of a function C called back
    stack: Cell<usize>,                // where the C stack is to end
}

/// Rhai counts from 1 in each call from outside, and the console wants what
/// was done since it last asked.
#[derive(Default)]
struct Operations {
    last: Cell<u64>,
    before: Cell<u64>,
    told: Cell<u64>,
}

impl Operations {
    const STEP: u64 = 4096;

    fn tick(&self, host: &Host, now: u64) -> bool {
        let last = self.last.replace(now);

        if now <= last {
            self.before.set(self.before.get() + last);
        }

        now % Self::STEP == 0 && self.tell(host)
    }

    fn tell(&self, host: &Host) -> bool {
        let total = self.before.get() + self.last.get();
        let new = total - self.told.replace(total);

        new > 0 && (host.progress)(host.data, new)
    }
}

/// How deep functions may call each other, where the C stack is enough: each
/// call takes about 5 KB of it.
const CALL_LEVELS: usize = 2000;

/// What is left of the C stack for the console's own functions.
const STACK_KEPT: usize = 128 * 1024;

/// A closure keeps the functions in sight where it is made, and calling it adds
/// them to the ones in sight there: each closure that runs inside of another
/// has twice as many. At this many they take a few MB, and soon after the
/// whole machine.
const FUNCTION_SETS: usize = 1 << 16;

fn stack_now() -> usize {
    let here = 0u8;
    std::ptr::from_ref(&here) as usize
}

impl State {
    /// Asked at each variable: code that calls itself forever ends in an error
    /// of the cart, and not of the program.
    fn check(&self, context: &EvalContext) -> Result<(), Failure> {
        if stack_now() < self.stack.get() {
            return fail("Stack overflow: too many functions calling each other");
        }

        if context.global_runtime_state().lib.len() > FUNCTION_SETS {
            return fail("too many closures running one inside of the other: make them functions");
        }

        Ok(())
    }

    /// Runs something that comes from outside of Rhai, which may be inside of
    /// a call of its own.
    fn enter<T>(&self, body: impl FnOnce() -> T) -> T {
        let now = stack_now();
        let left = (self.host.stack)(self.host.data, now);
        let before = self.stack.replace(now - left.saturating_sub(STACK_KEPT).min(now));

        let result = body();
        self.stack.set(before);
        result
    }

    fn set(&self, file: Option<&str>, name: &str, value: Dynamic) {
        match file {
            None | Some("") => _ = self.main.borrow_mut().insert(name.into(), value),
            Some(file) => _ = self.files.borrow_mut().entry(file.into()).or_default().insert(name.into(), value),
        }
    }

    fn get(&self, file: Option<&str>, name: &str) -> Option<Dynamic> {
        match file {
            None | Some("") => self.main.borrow().get(name).cloned(),
            Some(file) => self.files.borrow().get(file)?.get(name).cloned(),
        }
    }
}

fn fail<T>(text: impl Into<String>) -> Result<T, Failure> {
    Err(text.into().into())
}

/// A text for C, up to its first zero.
fn c_text(text: &str) -> CString {
    let end = text.find('\0').unwrap_or(text.len());
    CString::new(&text[..end]).unwrap_or_default()
}

fn from_c<'a>(text: *const c_char) -> Option<std::borrow::Cow<'a, str>> {
    // SAFETY: C gives NULL or a text that ends in zero and outlives the call
    (!text.is_null()).then(|| unsafe { CStr::from_ptr(text) }.to_string_lossy())
}

/// The texts of a call's arguments, alive until it returns.
type Texts = Vec<CString>;

fn to_c(value: &Dynamic, as_text: bool, texts: &mut Texts) -> Value {
    let mut out = Value::NIL;

    // a variable of the cart is a shared value
    if value.is_shared() {
        let plain = value.flatten_clone();
        let mut inner = to_c(&plain, as_text, texts);

        // a list or a function of it is asked for later: keep the shared one
        if !inner.item.is_null() {
            inner.item = (value as *const Dynamic).cast();
        }

        return inner;
    }

    if value.is_unit() {
        return out;
    }

    if !as_text {
        if let Ok(flag) = value.as_bool() {
            out.kind = Kind::Bool;
            out.int = flag.into();
            out.float = f64::from(u8::from(flag));
            return out;
        }

        if let Ok(int) = value.as_int() {
            out.kind = Kind::Int;
            out.int = int;
            out.float = int as f64;
            return out;
        }

        if let Ok(float) = value.as_float() {
            out.kind = Kind::Float;
            out.int = float as i64;
            out.float = float;
            return out;
        }

        if let Some(vector) = value.read_lock::<Vector>() {
            out.kind = Kind::Vector;
            out.batch = vector.batch();
            return out;
        }

        if value.is_array() || value.is_fnptr() {
            out.kind = if value.is_array() { Kind::List } else { Kind::Function };
            out.item = (value as *const Dynamic).cast();
            return out;
        }
    }

    let text = value.read_lock::<Vector>().map(|vector| vector.to_string());
    texts.push(c_text(&text.unwrap_or_else(|| value.to_string())));
    out.kind = Kind::Text;
    out.text = texts.last().map_or(null(), |text| text.as_ptr());
    out
}

fn from_value(value: &Value) -> Dynamic {
    match value.kind {
        Kind::Bool => (value.int != 0).into(),
        Kind::Int => (value.int as INT).into(),
        Kind::Float => (value.float as FLOAT).into(),
        Kind::Text => from_c(value.text).map_or(Dynamic::UNIT, |text| text.into_owned().into()),
        Kind::List if value.count > 0 && !value.list.is_null() => {
            // SAFETY: C's list has count values and lives until its next call
            let list = unsafe { std::slice::from_raw_parts(value.list, value.count as usize) };
            list.iter().map(from_value).collect::<Array>().into()
        }
        _ => Dynamic::UNIT,
    }
}

/// A number another language gives is a whole one when it can be: Rhai tells
/// 1 from 1.0, and an index has to be whole.
fn from_foreign(value: &Value) -> Dynamic {
    if value.kind == Kind::Float && value.float.fract() == 0.0 && value.float.abs() < 9.0e15 {
        return (value.float as INT).into();
    }

    from_value(value)
}

/// Calls the console's function `index`, or a foreign one.
fn call_host(
    state: &State,
    context: &NativeCallContext,
    texts: u32,
    args: &[&mut Dynamic],
    run: impl FnOnce(&mut Call) -> bool,
    name: &str,
    take: fn(&Value) -> Dynamic,
) -> Result<Dynamic, Failure> {
    let mut kept = Texts::new();
    let mut values = Vec::with_capacity(args.len());

    for (i, value) in args.iter().enumerate() {
        let as_text = i < 32 && texts >> i & 1 != 0;

        // a list writes its items with their own to_debug, which the engine knows
        values.push(if as_text && (value.is_array() || value.is_map()) {
            to_c(&context.call_native_fn_raw("to_string", true, &mut [&mut (*value).clone()])?, true, &mut kept)
        } else {
            to_c(value, as_text, &mut kept)
        });
    }

    let mut call = Call {
        argc: values.len() as i32,
        args: values.as_ptr(),
        ret: Value::NIL,
        error: null(),
        context: (context as *const NativeCallContext).cast(),
    };

    let done = run(&mut call);

    if let Some(failure) = state.failure.take() {
        return Err(failure);
    }

    if done {
        Ok(take(&call.ret))
    } else {
        fail(from_c(call.error).map_or_else(|| format!("{name} failed"), |text| text.into_owned()))
    }
}

/// More arguments than this go in a list, through a function of Rhai.
const MOST_ARGS: i32 = 10;

/// Rhai has no function of any number of arguments: each number of them is a
/// function. One of Dynamic takes any types, but Rhai finds it only after
/// trying 2^n mixes of types, so whole numbers, the usual ones, have theirs.
fn add_functions(engine: &mut Engine, state: &Rc<State>) -> Result<(), Failure> {
    let host = state.host.clone();
    let mut prelude = String::new();

    for index in 0..host.count {
        // SAFETY: C's table has count functions and lives as long as the program
        let function = unsafe { *host.functions.add(index as usize) };
        let name = from_c(function.name).unwrap_or_default().into_owned();
        let name = if name == PRINT { PRINT_TOKEN.to_string() } else { name };

        let add = |engine: &mut Engine, name: &str, types: Vec<TypeId>| {
            let state = state.clone();
            let label = name.to_string();

            engine.register_raw_fn(name, types, move |context, args| {
                let run = |call: &mut Call| (state.host.call)(state.host.data, index, call);
                call_host(&state, &context, function.texts, args, run, &label, from_value)
            });
        };

        for count in (function.min - function.points).max(0)..=function.max {
            if count > MOST_ARGS {
                let args: Vec<String> = (0..count).map(|i| format!("a{i}")).collect();
                let args = args.join(",");
                prelude += &format!("fn {name}({args}){{{name}_list([{args}])}}\n");
                continue;
            }

            add(engine, &name, vec![TypeId::of::<Dynamic>(); count as usize]);

            if count > 0 {
                add(engine, &name, vec![TypeId::of::<INT>(); count as usize]);
            }
        }

        if function.max > MOST_ARGS {
            let state = state.clone();

            engine.register_raw_fn(format!("{name}_list"), [TypeId::of::<Array>()], move |context, args| {
                let mut list = args[0].write_lock::<Array>().ok_or("a list, please")?;
                let args: Vec<&mut Dynamic> = list.iter_mut().collect();
                let run = |call: &mut Call| (state.host.call)(state.host.data, index, call);
                call_host(&state, &context, function.texts, &args, run, &name, from_value)
            });
        }
    }

    let prelude = engine.compile(prelude).map_err(|error| error.to_string())?;
    let module = Module::eval_ast_as_new(Scope::new(), &prelude, engine)?;
    engine.register_global_module(module.into());

    Ok(())
}

// Rhai's own print() gives its text to the engine and returns nothing, by its
// name: the cart's print is another word from the start.
const PRINT: &str = "print";
const PRINT_TOKEN: &str = "print_";

fn map_token(token: Token) -> Token {
    match token {
        Token::Identifier(word) | Token::Reserved(word) if word.as_str() == PRINT => {
            Token::Identifier(Box::new(PRINT_TOKEN.into()))
        }
        // words Rhai keeps for later, and functions here
        Token::Reserved(word) if matches!(word.as_str(), "sync" | "exit") => Token::Identifier(word),
        _ => token,
    }
}

/// The error, and the first of the calls it was in.
fn error_text(error: &EvalAltResult) -> String {
    const LINES: usize = 8;

    let text = error.to_string().replace(PRINT_TOKEN, PRINT);
    let mut lines: Vec<&str> = text.lines().take(LINES).collect();

    if text.lines().nth(LINES).is_some() {
        lines.push("...");
    }

    lines.join("\n")
}

/// `import "enemy" as enemy`: a file of the cart, in Rhai or in another
/// language, and nothing of the disk.
struct CartFiles(Rc<State>);

impl ModuleResolver for CartFiles {
    fn resolve(
        &self,
        engine: &Engine,
        _source: Option<&str>,
        path: &str,
        pos: Position,
    ) -> Result<Shared<Module>, Failure> {
        let state = &self.0;

        if let Some(module) = state.modules.borrow().get(path) {
            return Ok(module.clone());
        }

        let in_module = |error| EvalAltResult::ErrorInModule(path.into(), error, pos);
        let name = c_text(path);

        let Some(code) = from_c((state.host.script)(state.host.data, name.as_ptr())) else {
            let module: Shared<Module> = foreign_module(state, path).map_err(in_module)?.into();
            state.modules.borrow_mut().insert(path.into(), module.clone());
            return Ok(module);
        };

        if state.loading.borrow().iter().any(|file| file == path) {
            return Err(in_module("two files import each other".into()).into());
        }

        state.loading.borrow_mut().push(path.into());
        let module = load_file(engine, state, path, &code);
        state.loading.borrow_mut().pop();

        let module: Shared<Module> = module.map_err(in_module)?.into();
        state.modules.borrow_mut().insert(path.into(), module.clone());

        Ok(module)
    }
}

fn load_file(engine: &Engine, state: &State, name: &str, code: &str) -> Result<Module, Failure> {
    let mut ast = engine.compile(code)?;
    ast.set_source(name);

    let mut scope = Scope::new();
    let imports = run_statements(engine, state, &mut scope, &ast, Some(name))?;

    Module::eval_ast_as_new(scope, &imports, engine)
}

/// Runs a file's code outside of functions one statement at a time, so a
/// function one of them calls already finds the variables of the ones before.
/// Returns the file's functions with its imports, which are gone from Rhai's
/// memory after each run.
fn run_statements(
    engine: &Engine,
    state: &State,
    scope: &mut Scope,
    ast: &AST,
    file: Option<&str>,
) -> Result<AST, Failure> {
    let mut imports: Vec<Stmt> = Vec::new();
    let part = |statements: Vec<Stmt>| {
        let mut part = AST::new(statements, ast.shared_lib().clone());

        if let Some(file) = file {
            part.set_source(file);
        }

        part
    };

    for statement in ast.statements() {
        let first = scope.len();

        if matches!(statement, Stmt::Import(..)) {
            imports.push(statement.clone());
            engine.run_ast_with_scope(scope, &part(imports.clone()))?;
            continue;
        }

        let mut statements = imports.clone();
        statements.push(statement.clone());
        let result = engine.run_ast_with_scope(scope, &part(statements));

        share(state, scope, first, file);
        result?;
    }

    Ok(part(imports))
}

/// The variables a statement made, now shared.
fn share(state: &State, scope: &mut Scope, first: usize, file: Option<&str>) {
    let made: Vec<(String, bool, Dynamic)> = scope
        .iter_raw()
        .skip(first)
        .map(|(name, constant, value)| (name.to_string(), constant, value.clone()))
        .collect();

    for (name, constant, value) in made {
        if constant {
            state.set(file, &name, value);
        } else if let Some(variable) = scope.get_mut(&name) {
            let shared = value.into_shared();
            *variable = shared.clone();
            state.set(file, &name, shared);
        }
    }
}

/// A file in another language, as a module of its functions.
fn foreign_module(state: &Rc<State>, name: &str) -> Result<Module, Failure> {
    let file = Rc::new(c_text(name));
    let mut error = null();

    let Some(names) = from_c((state.host.foreign)(state.host.data, file.as_ptr(), &mut error)) else {
        return fail(from_c(error).map_or_else(|| format!("can't start '{name}'"), |text| text.into_owned()));
    };

    let mut module = Module::new();

    for function in names.lines().filter(|line| !line.is_empty()) {
        // nobody says how many arguments it takes: any number of them
        for count in 0..=MOST_ARGS {
            let state = state.clone();
            let file = file.clone();
            let foreign = c_text(function);
            let label = format!("{name}::{function}");

            let call = move |context: Option<NativeCallContext>, args: &mut [&mut Dynamic]| {
                let context = context.ok_or("no context")?;
                let run =
                    |call: &mut Call| (state.host.foreign_call)(state.host.data, file.as_ptr(), foreign.as_ptr(), call);
                call_host(&state, &context, 0, args, run, &label, from_foreign)
            };

            FuncRegistration::new(function).set_into_module_raw(
                &mut module,
                vec![TypeId::of::<Dynamic>(); count as usize],
                RhaiFunc::Method { func: Shared::new(call), has_context: true, is_pure: true, is_volatile: true },
            );
        }
    }

    module.build_index();
    Ok(module)
}

fn read_file(state: &State, name: &str) -> Dynamic {
    let name = c_text(name);
    let mut size = 0;
    let text = (state.host.read)(state.host.data, name.as_ptr(), &mut size);

    if text.is_null() {
        return Dynamic::UNIT;
    }

    // SAFETY: C's text has size bytes and lives as long as the cart
    let bytes = unsafe { std::slice::from_raw_parts(text.cast::<u8>(), size.max(0) as usize) };
    String::from_utf8_lossy(bytes).into_owned().into()
}

/// A running cart.
pub struct Machine {
    engine: Engine,
    state: Rc<State>,
    scope: RefCell<Scope<'static>>,
    code: RefCell<AST>, // the functions, and the imports they use
    names: RefCell<HashSet<String>>,
    text: RefCell<CString>, // the last one given to C
}

impl Machine {
    fn new(host: Host) -> Result<Self, Failure> {
        let state = Rc::new(State {
            host: Rc::new(host),
            main: RefCell::default(),
            files: RefCell::default(),
            modules: RefCell::default(),
            loading: RefCell::default(),
            operations: Operations::default(),
            failure: RefCell::default(),
            stack: Cell::default(),
        });

        let mut engine = Engine::new();

        // Rhai's own are for a server that runs anybody's script
        engine.set_max_expr_depths(128, 64);
        engine.set_max_call_levels(CALL_LEVELS);
        engine.set_module_resolver(CartFiles(state.clone()));
        engine.on_parse_token(|token, _, _| map_token(token));

        let variables = state.clone();
        engine.on_var(move |name, index, context| {
            variables.check(&context)?;

            // an index is how far from the end the variable is: a local one
            if index > 0 || context.scope().contains(name) {
                return Ok(None);
            }

            Ok(variables.get(context.source(), name))
        });

        if state.host.clocked {
            let counted = state.clone();
            engine.on_progress(move |now| counted.operations.tick(&counted.host, now).then(|| "stopped".into()));
        }

        let printed = state.clone();
        engine.on_debug(move |text, _, _| {
            let text = c_text(text);
            (printed.host.trace)(printed.host.data, text.as_ptr());
        });

        let files = state.clone();
        engine.register_fn("read_file", move |name: &str| read_file(&files, name));

        vector::register(&mut engine, &state.host);
        add_functions(&mut engine, &state)?;

        Ok(Self {
            engine,
            state,
            scope: RefCell::new(Scope::new()),
            code: RefCell::new(AST::empty()),
            names: RefCell::default(),
            text: RefCell::default(),
        })
    }

    /// Runs code of the main file: the cart's, or a line of the console.
    fn run(&self, code: &str) -> Result<(), Failure> {
        let new = self.engine.compile(code)?;
        let functions = self.code.borrow().merge(&new.clone_functions_only());
        let statements = AST::new(
            self.code.borrow().statements().iter().chain(new.statements()).cloned(),
            functions.shared_lib().clone(),
        );

        // in place before the code runs, which can call back in through another file
        *self.names.borrow_mut() = functions.iter_functions().map(|function| function.name.to_string()).collect();
        *self.code.borrow_mut() = functions;

        let mut scope = self.scope.take();
        let result = run_statements(&self.engine, &self.state, &mut scope, &statements, None);
        self.scope.replace(scope);
        self.state.operations.tell(&self.state.host);

        *self.code.borrow_mut() = result?;
        Ok(())
    }

    fn call(&self, name: &str, args: Vec<Dynamic>) -> Result<Option<Dynamic>, Failure> {
        if !self.names.borrow().contains(name) {
            return Ok(None);
        }

        let code = self.code.borrow().clone();
        // its imports, and no more than them
        let options = CallFnOptions::new().eval_ast(true).rewind_scope(true);
        let result = self.engine.call_fn_with_options::<Dynamic>(options, &mut Scope::new(), &code, name, args);
        self.state.operations.tell(&self.state.host);

        result.map(Some)
    }

    fn keep(&self, text: &str) -> *const c_char {
        *self.text.borrow_mut() = c_text(text);
        self.text.borrow().as_ptr()
    }
}

impl Drop for Machine {
    fn drop(&mut self) {
        // the functions of the engine hold the state, and it their modules
        self.state.main.take();
        self.state.files.take();
        self.state.modules.take();
    }
}

fn guard<T>(or: T, body: impl FnOnce() -> T) -> T {
    catch_unwind(AssertUnwindSafe(body)).unwrap_or(or)
}

/// # Safety
/// `host` and what it points at outlive the machine.
#[no_mangle]
pub unsafe extern "C" fn tic80rhai_new(host: *const Host) -> *mut Machine {
    let host = unsafe { *host };
    guard(std::ptr::null_mut(), || {
        Machine::new(host).map_or(std::ptr::null_mut(), |machine| Box::into_raw(Box::new(machine)))
    })
}

/// # Safety
/// `machine` came from `tic80rhai_new` and isn't used again.
#[no_mangle]
pub unsafe extern "C" fn tic80rhai_free(machine: *mut Machine) {
    guard((), || drop(unsafe { Box::from_raw(machine) }));
}

/// Runs code, NULL when it went well or the text of the error.
///
/// # Safety
/// `machine` came from `tic80rhai_new`, and `code` ends in zero.
#[no_mangle]
pub unsafe extern "C" fn tic80rhai_run(machine: *const Machine, code: *const c_char) -> *const c_char {
    let machine = unsafe { &*machine };

    guard(BROKEN.as_ptr(), || match machine.state.enter(|| machine.run(&from_c(code).unwrap_or_default())) {
        Ok(()) => null(),
        Err(error) => machine.keep(&error_text(&error)),
    })
}

const BROKEN: &CStr = c"Rhai stopped with an error of its own";

/// Calls a function of the cart. `ret` is what it gave, or the error's text.
///
/// # Safety
/// `machine` came from `tic80rhai_new`, and `args` has `argc` values.
#[no_mangle]
pub unsafe extern "C" fn tic80rhai_call(
    machine: *const Machine,
    name: *const c_char,
    args: *const Value,
    argc: i32,
    ret: *mut Value,
) -> Outcome {
    let machine = unsafe { &*machine };
    let ret = unsafe { &mut *ret };
    let broken = Value { kind: Kind::Text, text: BROKEN.as_ptr(), ..Value::NIL };
    *ret = Value::NIL;

    let (outcome, value) = guard((Outcome::Failed, broken), || {
        let args = if argc > 0 { unsafe { std::slice::from_raw_parts(args, argc as usize) } } else { &[] };
        let args = args.iter().map(from_foreign).collect();

        match machine.state.enter(|| machine.call(&from_c(name).unwrap_or_default(), args)) {
            Ok(None) => (Outcome::Missing, Value::NIL),
            Ok(Some(value)) => {
                let mut texts = Texts::new();
                let mut out = to_c(&value.flatten(), false, &mut texts);

                match out.kind {
                    Kind::Text => out.text = machine.keep(&texts.pop().unwrap_or_default().to_string_lossy()),
                    Kind::Nil | Kind::Bool | Kind::Int | Kind::Float => (),
                    _ => out = Value::NIL, // it stays here
                }

                (Outcome::Done, out)
            }
            Err(error) => {
                (Outcome::Failed, Value { kind: Kind::Text, text: machine.keep(&error_text(&error)), ..Value::NIL })
            }
        }
    });

    *ret = value;
    outcome
}

/// Whether the cart has a function of that name.
///
/// # Safety
/// `machine` came from `tic80rhai_new`, and `name` ends in zero.
#[no_mangle]
pub unsafe extern "C" fn tic80rhai_has(machine: *const Machine, name: *const c_char) -> bool {
    let machine = unsafe { &*machine };
    guard(false, || machine.names.borrow().contains(&*from_c(name).unwrap_or_default()))
}

/// The number at `index` of a list, or nil: `item` is the one of its Value.
///
/// # Safety
/// `item` came in the call that is running.
#[no_mangle]
pub unsafe extern "C" fn tic80rhai_item(item: *const c_void, index: i32) -> Value {
    let list = unsafe { &*item.cast::<Dynamic>() };

    guard(Value::NIL, || {
        let Some(list) = list.read_lock::<Array>() else { return Value::NIL };
        let Some(value) = usize::try_from(index).ok().and_then(|index| list.get(index)) else { return Value::NIL };
        let value = to_c(value, false, &mut Texts::new());

        // a number is all a console's list holds
        if matches!(value.kind, Kind::Bool | Kind::Int | Kind::Float) {
            value
        } else {
            Value::NIL
        }
    })
}

/// Calls a function C got as an argument, with whole numbers. What it gives
/// goes in `ret`, up to `count` numbers. An error waits for the call to end.
///
/// # Safety
/// `machine` came from `tic80rhai_new`, and the rest from the running call.
#[no_mangle]
pub unsafe extern "C" fn tic80rhai_invoke(
    machine: *const Machine,
    context: *const c_void,
    item: *const c_void,
    args: *const i32,
    argc: i32,
    ret: *mut Value,
    count: i32,
) -> i32 {
    let machine = unsafe { &*machine };
    let context = unsafe { &*context.cast::<NativeCallContext>() };
    let function = unsafe { &*item.cast::<Dynamic>() };
    let args = unsafe { std::slice::from_raw_parts(args, argc.max(0) as usize) };
    let ret = unsafe { std::slice::from_raw_parts_mut(ret, count.max(0) as usize) };

    guard(-1, || {
        if machine.state.failure.borrow().is_some() {
            return -1;
        }

        let Some(function) = function.flatten_clone().try_cast::<FnPtr>() else { return -1 };
        let args: Vec<Dynamic> = args.iter().map(|&value| INT::from(value).into()).collect();

        match function.call_raw(context, None, args) {
            Ok(value) => {
                let value = value.flatten();
                let mut texts = Texts::new();

                if let Some(list) = value.read_lock::<Array>() {
                    for (to, from) in ret.iter_mut().zip(list.iter()) {
                        *to = to_c(from, false, &mut texts);
                    }

                    return list.len().min(ret.len()) as i32;
                }

                match ret.first_mut() {
                    Some(first) => *first = to_c(&value, false, &mut texts),
                    None => return 0,
                }

                1
            }
            Err(error) => {
                machine.state.failure.replace(Some(error));
                -1
            }
        }
    })
}
