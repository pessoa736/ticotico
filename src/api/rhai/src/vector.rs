//! `vec(1, 2, 3)`: a batch of vectors in the vVPU RAM (src/core/vpu.h), with
//! Rhai's operators and the methods the other languages have. Two variables
//! can hold the same one, as in them: `copy()` makes another.

use crate::{Failure, Host};
use rhai::{
    Array, Dynamic, Engine, EvalAltResult, FuncRegistration, Module, NativeCallContext, RhaiFunc, Shared, FLOAT, INT,
};
use std::fmt;
use std::rc::Rc;

/// `tic_vpu_batch` of src/core/core.h.
#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct Batch {
    pub offset: i32,
    pub count: i32,
    pub dim: i32,
}

struct Owner {
    host: Rc<Host>,
    batch: Batch,
}

impl Drop for Owner {
    fn drop(&mut self) {
        (self.host.vector_free)(self.host.data, &self.batch);
    }
}

#[derive(Clone)]
pub struct Vector(Rc<Owner>);

/// `tic_vpu_op`.
#[derive(Clone, Copy)]
#[repr(i32)]
enum Op {
    Add,
    Sub,
    Mul,
    Div,
    Min,
    Max,
}

/// `tic_vpu_do`.
#[derive(Clone, Copy)]
#[repr(i32)]
#[allow(dead_code)]
enum Do {
    Op,
    OpK,
    Madd,
    Lerp,
    Wrap,
    Clamp,
    Floor,
    Normalize,
    Length,
    Dot,
    Distance,
    Cross,
    Matmul,
    Rotate,
    Theta,
}

fn fail<T>(text: String) -> Result<T, Failure> {
    Err(text.into())
}

pub fn number(value: &Dynamic) -> Result<f32, Failure> {
    if let Ok(int) = value.as_int() {
        return Ok(int as f32);
    }

    value.as_float().map(|float| float as f32).or_else(|kind| fail(format!("a vector takes numbers, not {kind}")))
}

impl Vector {
    pub fn batch(&self) -> Batch {
        self.0.batch
    }

    fn new(host: &Rc<Host>, count: i32, dim: i32) -> Result<Self, Failure> {
        let mut batch = Batch { offset: 0, count: 0, dim: 0 };

        if count < 1 || dim < 1 {
            return fail("a vector needs a size".into());
        }

        if !(host.vector_new)(host.data, count, dim, &mut batch) {
            return fail("the vVPU RAM is full (64 KB)".into());
        }

        Ok(Self(Rc::new(Owner { host: host.clone(), batch })))
    }

    fn of(host: &Rc<Host>, values: &[f32]) -> Result<Self, Failure> {
        let new = Self::new(host, 1, values.len() as i32)?;
        new.write(0, values);
        Ok(new)
    }

    /// The numbers from `at` on. Nothing runs between taking them and using
    /// them, so no batch moves or goes.
    fn data(&self) -> *mut f32 {
        (self.0.host.vector_data)(self.0.host.data, &self.0.batch)
    }

    fn len(&self) -> usize {
        self.0.batch.count as usize * self.0.batch.dim as usize
    }

    fn read(&self, at: usize, count: usize) -> Vec<f32> {
        let count = count.min(self.len().saturating_sub(at));
        // SAFETY: at + count is inside of the batch
        unsafe { std::slice::from_raw_parts(self.data().add(at), count) }.to_vec()
    }

    fn write(&self, at: usize, values: &[f32]) {
        let count = values.len().min(self.len().saturating_sub(at));
        // SAFETY: as in read, and values is never the vVPU's own memory
        unsafe { std::ptr::copy_nonoverlapping(values.as_ptr(), self.data().add(at), count) }
    }

    fn run(&self, what: Do, op: Op, a: &Self, b: &Self, k: f32) -> bool {
        let host = &self.0.host;
        (host.vector_run)(host.data, what as i32, op as i32, &self.0.batch, &a.0.batch, &b.0.batch, k)
    }

    fn shape(&self, other: &Self) -> Result<(i32, i32), Failure> {
        let (a, b) = (self.0.batch, other.0.batch);
        let fits = |a, b| a == b || a == 1 || b == 1;

        if fits(a.count, b.count) && fits(a.dim, b.dim) {
            Ok((a.count.max(b.count), a.dim.max(b.dim)))
        } else {
            fail(format!("vectors of {}x{} and {}x{} don't go together", a.count, a.dim, b.count, b.dim))
        }
    }

    fn op(&self, op: Op, other: &Self) -> Result<Self, Failure> {
        let (count, dim) = self.shape(other)?;
        let out = Self::new(&self.0.host, count, dim)?;
        out.run(Do::Op, op, self, other, 0.0);
        Ok(out)
    }

    fn op_number(&self, op: Op, k: f32) -> Result<Self, Failure> {
        let out = self.like()?;
        out.run(Do::OpK, op, self, self, k);
        Ok(out)
    }

    fn like(&self) -> Result<Self, Failure> {
        Self::new(&self.0.host, self.0.batch.count, self.0.batch.dim)
    }

    fn unary(&self, what: Do) -> Result<Self, Failure> {
        let out = self.like()?;
        out.run(what, Op::Add, self, self, 0.0);
        Ok(out)
    }

    fn copy(&self) -> Result<Self, Failure> {
        let out = self.like()?;
        out.write(0, &self.read(0, self.len()));
        Ok(out)
    }

    /// Changes this vector itself, and gives it back to go on.
    fn change(&self, what: Do, a: &Self, b: &Self, k: f32) -> Result<Self, Failure> {
        for other in [a, b] {
            let (to, from) = (self.0.batch, other.0.batch);

            if !((from.count == to.count || from.count == 1) && (from.dim == to.dim || from.dim == 1)) {
                return fail(format!("vectors of {}x{} don't go into {}x{}", from.count, from.dim, to.count, to.dim));
            }
        }

        self.run(what, Op::Add, a, b, k);
        Ok(self.clone())
    }

    /// One number for one vector, a batch of them for a batch.
    fn measure(&self, what: Do, other: &Self) -> Result<Dynamic, Failure> {
        let (count, _) = self.shape(other)?;
        let out = Self::new(&self.0.host, count, 1)?;
        out.run(what, Op::Add, self, other, 0.0);
        Ok(out.single())
    }

    fn single(self) -> Dynamic {
        if self.0.batch.count == 1 && self.0.batch.dim == 1 {
            FLOAT::from(self.read(0, 1)[0]).into()
        } else {
            Dynamic::from(self)
        }
    }

    fn cross(&self, other: &Self) -> Result<Dynamic, Failure> {
        let (count, dim) = self.shape(other)?;

        if !(2..=3).contains(&dim) {
            return fail("cross takes 2D or 3D vectors".into());
        }

        let out = Self::new(&self.0.host, count, if dim == 2 { 1 } else { 3 })?;
        out.run(Do::Cross, Op::Add, self, other, 0.0);
        Ok(if dim == 2 { out.single() } else { Dynamic::from(out) })
    }

    fn matrix(&self, other: &Self) -> Result<Self, Failure> {
        let (a, m) = (self.0.batch, other.0.batch);

        if m.count != a.dim {
            return fail(format!("a matrix for vectors of {} needs {} rows", a.dim, a.dim));
        }

        let out = Self::new(&self.0.host, a.count, m.dim)?;
        out.run(Do::Matmul, Op::Add, self, other, 0.0);
        Ok(out)
    }

    fn rotate(&self, angle: f32) -> Result<Self, Failure> {
        if self.0.batch.dim != 2 {
            return fail("rotate takes 2D vectors".into());
        }

        let out = self.like()?;
        out.run(Do::Rotate, Op::Add, self, self, angle);
        Ok(out)
    }

    fn theta(&self) -> Result<Dynamic, Failure> {
        if self.0.batch.dim != 2 {
            return fail("gettheta takes 2D vectors".into());
        }

        self.measure(Do::Theta, self)
    }

    fn component(&self, index: usize) -> Result<Dynamic, Failure> {
        if self.0.batch.count != 1 {
            return fail("a batch has no x: take one of its vectors, b[i]".into());
        }

        Ok(self.read(index, 1).first().map_or(Dynamic::UNIT, |&value| FLOAT::from(value).into()))
    }

    fn set_component(&self, index: usize, value: &Dynamic) -> Result<(), Failure> {
        if self.0.batch.count != 1 || index >= self.len() {
            return fail("the vector has no such component".into());
        }

        self.write(index, &[number(value)?]);
        Ok(())
    }

    /// A component of a vector, or a vector of a batch.
    fn get(&self, index: INT) -> Result<Dynamic, Failure> {
        let batch = self.0.batch;
        let size = if batch.count == 1 { batch.dim } else { batch.count };

        if index < 0 || index >= INT::from(size) {
            return fail(format!("the vector has no {index}: it goes from 0 to {}", size - 1));
        }

        if batch.count == 1 {
            return self.component(index as usize);
        }

        let dim = batch.dim as usize;
        Self::of(&self.0.host, &self.read(index as usize * dim, dim)).map(Dynamic::from)
    }

    fn set(&self, index: INT, value: &Dynamic) -> Result<(), Failure> {
        let batch = self.0.batch;

        if batch.count == 1 {
            return if index < 0 {
                fail(format!("the vector has no {index}"))
            } else {
                self.set_component(index as usize, value)
            };
        }

        let dim = batch.dim as usize;

        match value.read_lock::<Self>() {
            Some(row) if index >= 0 && index < INT::from(batch.count) && row.len() == dim => {
                let row = row.read(0, dim);
                self.write(index as usize * dim, &row);
                Ok(())
            }
            _ => fail(format!("a batch's vector takes a vector of {dim}")),
        }
    }

    fn list(&self) -> Array {
        let numbers = |values: &[f32]| values.iter().map(|&value| FLOAT::from(value).into()).collect::<Array>();
        let values = self.read(0, self.len());

        if self.0.batch.count == 1 {
            numbers(&values)
        } else {
            values.chunks(self.0.batch.dim as usize).map(|row| numbers(row).into()).collect()
        }
    }
}

impl fmt::Display for Vector {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        if self.0.batch.count > 1 {
            return write!(f, "vec batch {}x{}", self.0.batch.count, self.0.batch.dim);
        }

        let values: Vec<String> = self.read(0, self.len()).iter().map(|value| format!("{value:?}")).collect();
        write!(f, "vec({})", values.join(", "))
    }
}

/// vec(1, 2), vec([1, 2]) and vec([[1, 2], [3, 4]])
fn create(host: &Rc<Host>, args: &[&mut Dynamic]) -> Result<Vector, Failure> {
    let numbers = |list: &[Dynamic]| list.iter().map(number).collect::<Result<Vec<f32>, Failure>>();

    if let [only] = args {
        if let Some(list) = only.read_lock::<Array>() {
            let Some(first) = list.first().and_then(|first| first.read_lock::<Array>().map(|row| row.len())) else {
                return Vector::of(host, &numbers(&list)?);
            };

            let out = Vector::new(host, list.len() as i32, first as i32)?;

            for (i, row) in list.iter().enumerate() {
                match row.read_lock::<Array>() {
                    Some(row) if row.len() == first => out.write(i * first, &numbers(&row)?),
                    _ => return fail(format!("each vector of the batch takes {first} numbers")),
                }
            }

            return Ok(out);
        }
    }

    let values = args.iter().map(|value| number(value)).collect::<Result<Vec<f32>, Failure>>()?;
    Vector::of(host, &values)
}

/// vec::batch(count, dim, ...fill)
fn batch(host: &Rc<Host>, args: &[&mut Dynamic]) -> Result<Vector, Failure> {
    let size = |value: &Dynamic| {
        let size = value.as_int().or_else(|_| fail("vec::batch takes a count and a dim".into()))?;
        Ok::<i32, Failure>(size.clamp(0, 0xffff) as i32)
    };

    let (count, dim) = (size(args[0])?, size(args[1])?);
    let mut row = args[2..].iter().map(|value| number(value)).collect::<Result<Vec<f32>, Failure>>()?;
    let out = Vector::new(host, count, dim)?;

    row.resize(dim as usize, 0.0);

    if row.iter().any(|&value| value != 0.0) {
        for i in 0..count as usize {
            out.write(i * dim as usize, &row);
        }
    }

    Ok(out)
}

const MOST: usize = 8; // numbers vec() takes one by one

pub fn register(engine: &mut Engine, host: &Rc<Host>) {
    use std::any::TypeId;

    engine.register_type_with_name::<Vector>("vec");

    for count in 1..=MOST {
        for kind in [TypeId::of::<Dynamic>(), TypeId::of::<INT>(), TypeId::of::<FLOAT>()] {
            let host = host.clone();
            engine.register_raw_fn("vec", vec![kind; count], move |_: NativeCallContext, args| create(&host, args));
        }
    }

    let mut module = Module::new();

    for count in 2..=2 + MOST {
        let host = host.clone();
        let make = move |_: Option<NativeCallContext>, args: &mut [&mut Dynamic]| batch(&host, args).map(Dynamic::from);

        FuncRegistration::new("batch").set_into_module_raw(
            &mut module,
            vec![TypeId::of::<Dynamic>(); count],
            RhaiFunc::Method { func: Shared::new(make), has_context: false, is_pure: true, is_volatile: true },
        );
    }

    engine.register_static_module("vec", module.into());

    macro_rules! operators {
        ($($name:literal $op:expr),*) => {$(
            engine.register_fn($name, |a: &mut Vector, b: Vector| a.op($op, &b));
            engine.register_fn($name, |a: &mut Vector, b: INT| a.op_number($op, b as f32));
            engine.register_fn($name, |a: &mut Vector, b: FLOAT| a.op_number($op, b as f32));
            engine.register_fn($name, |a: INT, b: Vector| Vector::of(&b.0.host, &[a as f32])?.op($op, &b));
            engine.register_fn($name, |a: FLOAT, b: Vector| Vector::of(&b.0.host, &[a as f32])?.op($op, &b));
        )*};
    }

    operators!("+" Op::Add, "-" Op::Sub, "*" Op::Mul, "/" Op::Div, "min" Op::Min, "max" Op::Max);

    engine.register_fn("-", |a: &mut Vector| a.op_number(Op::Mul, -1.0));
    engine.register_fn("==", |a: &mut Vector, b: Vector| {
        (a.0.batch.count, a.0.batch.dim) == (b.0.batch.count, b.0.batch.dim) && a.read(0, a.len()) == b.read(0, b.len())
    });
    engine.register_fn("!=", |a: &mut Vector, b: Vector| {
        (a.0.batch.count, a.0.batch.dim) != (b.0.batch.count, b.0.batch.dim) || a.read(0, a.len()) != b.read(0, b.len())
    });

    engine.register_fn("neg", |a: &mut Vector| a.op_number(Op::Mul, -1.0));
    engine.register_fn("floor", |a: &mut Vector| a.unary(Do::Floor));
    engine.register_fn("norm", |a: &mut Vector| a.unary(Do::Normalize));
    engine.register_fn("copy", |a: &mut Vector| a.copy());
    engine.register_fn("len", |a: &mut Vector| {
        let own = a.clone();
        a.measure(Do::Length, &own)
    });

    // in place
    engine.register_fn("madd", |a: &mut Vector, b: Vector| a.change(Do::Madd, &b, &b, 1.0));
    engine.register_fn("madd", |a: &mut Vector, b: Vector, k: FLOAT| a.change(Do::Madd, &b, &b, k as f32));
    engine.register_fn("madd", |a: &mut Vector, b: Vector, k: INT| a.change(Do::Madd, &b, &b, k as f32));
    engine.register_fn("lerp", |a: &mut Vector, b: Vector, k: FLOAT| a.change(Do::Lerp, &b, &b, k as f32));
    engine.register_fn("lerp", |a: &mut Vector, b: Vector, k: INT| a.change(Do::Lerp, &b, &b, k as f32));

    fn vector(host: &Rc<Host>, value: &Dynamic) -> Result<Vector, Failure> {
        match value.read_lock::<Vector>() {
            Some(vector) => Ok(vector.clone()),
            None => Vector::of(host, &[number(value)?]),
        }
    }

    engine.register_fn("wrap", |a: &mut Vector, size: Dynamic| {
        let size = vector(&a.0.host, &size)?;
        a.change(Do::Wrap, &size, &size, 0.0)
    });
    engine.register_fn("wrap", |a: &mut Vector, w: Dynamic, h: Dynamic| {
        let size = Vector::of(&a.0.host, &[number(&w)?, number(&h)?])?;
        a.change(Do::Wrap, &size, &size, 0.0)
    });
    engine.register_fn("clamp", |a: &mut Vector, low: Dynamic, high: Dynamic| {
        let (low, high) = (vector(&a.0.host, &low)?, vector(&a.0.host, &high)?);
        a.change(Do::Clamp, &low, &high, 0.0)
    });

    engine.register_fn("dot", |a: &mut Vector, b: Vector| a.measure(Do::Dot, &b));
    engine.register_fn("dist", |a: &mut Vector, b: Vector| a.measure(Do::Distance, &b));
    engine.register_fn("cross", |a: &mut Vector, b: Vector| a.cross(&b));
    engine.register_fn("mat", |a: &mut Vector, b: Vector| a.matrix(&b));
    engine.register_fn("rotate", |a: &mut Vector, angle: FLOAT| a.rotate(angle as f32));
    engine.register_fn("rotate", |a: &mut Vector, angle: INT| a.rotate(angle as f32));
    engine.register_fn("gettheta", |a: &mut Vector| a.theta());

    engine.register_fn("list", |a: &mut Vector| a.list());
    engine.register_fn("to_string", |a: &mut Vector| a.to_string());
    engine.register_fn("to_debug", |a: &mut Vector| a.to_string());

    for (index, name) in ["x", "y", "z", "w"].into_iter().enumerate() {
        engine.register_get(name, move |a: &mut Vector| a.component(index));
        engine.register_set(name, move |a: &mut Vector, value: Dynamic| a.set_component(index, &value));
    }

    engine.register_get("count", |a: &mut Vector| INT::from(a.0.batch.count));
    engine.register_get("dim", |a: &mut Vector| INT::from(a.0.batch.dim));

    engine.register_indexer_get(|a: &mut Vector, index: INT| a.get(index));
    engine.register_indexer_set(|a: &mut Vector, index: INT, value: Dynamic| -> Result<(), Box<EvalAltResult>> {
        a.set(index, &value)
    });
}
