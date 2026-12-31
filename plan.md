# Plano do Ticotico

Começou em 20 de dezembro de 2026, como o plano da patch do TIC-80, e foi revisado em 26 de dezembro · Davi

O [ROADMAP.md](ROADMAP.md) tem o que falta fazer, em forma de lista de tarefas, e o [CHANGELOG.md](CHANGELOG.md) tem o que já está pronto. Aqui ficam as medidas e os motivos de cada escolha.

O Ticotico é uma distribuição baseada no TIC-80, o oficial 1.5-dev com o que você queria e ele não tem. Até 25 de dezembro era o branch `fork` do seu fork; hoje é um repositório próprio, [pessoa736/ticotico](https://github.com/pessoa736/ticotico). Onde este texto diz "o fork", leia Ticotico.

- **O que entra:** vários scripts num cart, TypeScript, Rust, Rhai, vVPU, Lua 5.5, C, projeto num repo git, sugestões e checagem no editor, clock de console antigo e o conserto de um bug do oficial.
- **O que vai para o oficial:** só correções, hoje o `fix/lang-chunk`. As features são para uso próprio, e boa parte delas o autor já recusou: arquivos dentro do cart, limite de CPU e compilador embutido.

Os tempos deste documento saíram de uma máquina de teste com 2 núcleos. No seu PC os números mudam, mas a proporção entre as linguagens deve ficar parecida.

## O ponto de partida

O `main` do seu [fork do TIC-80](https://github.com/pessoa736/TIC-80) é igual ao oficial desde 20 de dezembro e compila a partir de um clone limpo. O repositório se chamava `TIC-80-lua54` e foi renomeado no mesmo dia. O código anterior está no branch `antigo/lua54`, com estes problemas:

| Problema no código antigo | O que acontece | No `main` novo |
| --- | --- | --- |
| `vendor/lua` aponta para o commit `ab5cef04` | Esse commit não existe no repositório do Lua, e o `git submodule update` para ali | Resolvido |
| `.gitmodules` sem `quickjs`, `wasm3` e outros 8 | JS e WASM nem baixam | Resolvido |
| 367 commits atrás do oficial, 18 à frente | Um merge direto dá conflito em 11 arquivos; o pior é o `console.c`, com cerca de 1.300 linhas suas | Resolvido, mas suas 18 mudanças precisam ser portadas à mão |
| Template de Rust antigo | Falha no link com Rust 1.97 (`undefined symbol: btn`) | Resolvido |
| `export` baixa o player do tic80.com | O jogo exportado roda no player oficial, sem nada do fork | Resolvido em 26/12: o `export` usa o jogador do Ticotico |

O GitHub aceita [um fork por conta](https://lists.boost.org/archives/list/boost@lists.boost.org/thread/HJXHURCFA3DJBBTBW2FUIGI2I4DNQEZA/) para cada repositório. Por isso este foi reaproveitado, em vez de criar outro:

- [x] Copiar o `main` antigo para o branch `antigo/lua54`
- [x] Trazer o `main` do fork para o commit atual do oficial
- [x] Renomear o repositório para `TIC-80`
- [x] `io` e `os` só do fantasy computer (Lua)

## Branches

Tudo o que o Ticotico acrescenta fica num branch só, o `master` do repositório dele. Só as correções para o oficial (`fix/...`, hoje o `fix/lang-chunk`) têm branch próprio, no pessoa736/TIC-80, saindo do `main` do oficial. A última coluna diz o que o oficial acharia de cada parte; a decisão de 25 de dezembro é não propor nenhuma feature.

| Branch | Entrega | Tamanho | Chance no oficial |
| --- | --- | --- | --- |
| `fix/lang-chunk` | Conserta um bug: ao salvar, o cart perde a linguagem gravada fora do comentário script: | 1 linha + teste | Sim, e é o melhor primeiro PR |
| `master` | Lua 5.5 escolhido pela linha `-- lua: 5.5`; sem ela, o cart fica no 5.3 | Pequeno | Possível: o autor [deixou essa porta aberta](https://github.com/nesbox/TIC-80/issues/1126) |
| `master` | Linguagem `ts` | Pequeno | Possível, abrindo uma issue antes. Em 2017 ele [recusou pelo peso](https://github.com/nesbox/TIC-80/issues/290) do compilador inteiro, e o Sucrase é leve |
| `master` | Vários arquivos e linguagens num cart | Grande | Não: [recusado em 6 de dezembro](https://github.com/nesbox/TIC-80/issues/569) |
| `master` | Projeto em pasta e tela de git no editor, no PC e no celular | Grande | Não: para projeto em vários arquivos, ele [indica ferramentas externas](https://github.com/nesbox/TIC-80/issues/2639) |
| `master` | `script: rust` com compilação no Ctrl+R | Médio | Baixa: ele prefere [cart com o WASM pronto](https://github.com/nesbox/TIC-80/issues/1849) |
| `master` | Vetores e lotes, com RAM própria | Grande | Baixa: função nova da API precisa existir nas 15 linguagens |
| `master` | Clock de console antigo para a CPU e a vVPU | Médio | Não: ele [recusou limite de CPU](https://github.com/nesbox/TIC-80/issues/1788) em dezembro |
| `master` | Linguagem `rhai` | Médio | Baixa: obriga a ter Rust na build |

Linguagem nova de colaborador entra mesmo: [YueScript](https://github.com/nesbox/TIC-80/pull/2743), [MiniScript](https://github.com/nesbox/TIC-80/pull/2992), [Forth](https://github.com/nesbox/TIC-80/pull/2947) e [Gravity](https://github.com/nesbox/TIC-80/pull/3083) foram aceitos assim.

Duas regras evitam dor de cabeça:

- **Um branch de PR não depende de outro.** Cada correção vai sozinha.
- **Atualize com rebase** em cima do `main` oficial antes de abrir o PR. Ele recebeu 367 commits desde que seu fork saiu.

Os documentos, este plano e o roadmap, ficam no branch [`doc`](https://github.com/pessoa736/ticotico/tree/doc) do Ticotico. Ele não tem nenhum commit em comum com os outros branches, então o GitHub não consegue abrir PR dele nem para ele.

## TypeScript

O cart TypeScript vira JavaScript na hora de rodar e usa o QuickJS que o TIC-80 já tem. Quem converte é o [Sucrase](https://github.com/alangpierce/sucrase) (licença MIT), embutido no binário, do mesmo jeito que o compilador do Fennel já vai embutido hoje.

Isso rodou no núcleo do TIC-80 com classes, genéricos, interfaces e enum:

- **Tamanho:** 201 KB embutidos (47 KB comprimidos).
- **Tempo:** 16 ms para carregar e cerca de 2,8 ms por KB de código. Um cart de 47 KB é convertido em 0,13 s.
- **Erros:** a linha do erro é a mesma do arquivo `.ts`, porque o Sucrase não mexe nas quebras de linha.

**Limites:** ele só apaga os tipos, não confere. A checagem fica no VS Code, com um `tic80.d.ts` que o plano também entrega.

| O que muda | Onde |
| --- | --- |
| Binding de JS separado em `jsapi`, como o Lua já faz com `luaapi` | `src/api/js.c`, `src/api/jsapi.c` |
| Linguagem `ts`, extensão `.ts` | `src/api/ts.c`, `src/script.c`, `cmake/ts.cmake` |
| Sucrase empacotado | `vendor/sucrase/` |
| Tipos da API, gerados a partir de `TIC_API_LIST` | `templates/typescript/tic80.d.ts` |
| Demo, bunnymark e teste de conformidade | `demos/`, `tests/conformance/probes/ts.ts` |

## Rust

A fonte em Rust fica no cart, o `rustc` do seu computador compila para WASM, e o resultado vai no chunk binário que o TIC-80 já tem. O TIC-80 não embute compilador nenhum: ele só chama o que estiver instalado.

1. Você escreve o cart com `// script: rust` e aperta Ctrl+R.
2. O TIC-80 compara o hash da fonte com o hash da última compilação. Se for igual, roda direto.
3. Se mudou, ele grava a fonte e o `tic80.rs` (a API) numa pasta temporária e chama o `rustc`.
4. Erro de compilação aparece no console, com a linha do cart. Se compilou, o WASM entra no cart e roda.

Dispensar o cargo é o que deixa isso rápido. Com o Rust 1.97, um cart com `Vec` e `format!` compilou assim:

| Modo | Tempo | WASM |
| --- | --- | --- |
| `rustc` sem LTO, para o Ctrl+R | 0,16 s | 22 KB |
| `rustc` com LTO, para exportar | 0,75 a 1 s | 18 KB |

**Limites:**

- **Sem crates**, por causa do `rustc` direto. Quem quiser crate continua com o template de cargo e `import binary`.
- **256 KB** é o máximo do WASM no cart. O programa tem 160 KB de memória, já descontados os 96 KB do console.
- **O WASM é interpretado** (wasm3), não nativo. Movendo 10 mil partículas, deu 2,3 vezes a velocidade do Lua; escrevendo pixels direto na RAM, 7 vezes.
- **Nada do seu computador entra no cart.** Um `include_str!` malicioso copiaria um arquivo seu para dentro do cart. O plano era só compilar quando você pedisse; ficou melhor recusar, antes de compilar, tudo o que lê a máquina. Um cart baixado roda o WASM que veio junto, e compila se a fonte dele não for a do módulo, como no C.

Na web e no celular dá para rodar um cart Rust, mas não para editar.

### O que o oficial pensa de Rust

O oficial aceita Rust do jeito dele: compilado fora, com o cargo, e colocado no cart já pronto. O [template oficial](https://github.com/nesbox/TIC-80/tree/main/templates/rust) gera um `cart.wasm`, que entra com `import binary`.

- **Compilador dentro do TIC-80, não.** Em 6 de dezembro o nesbox fechou a [#1849](https://github.com/nesbox/TIC-80/issues/1849) dizendo que carts levam o WASM binário. Em 2022, o colaborador joshgoebel [escreveu](https://github.com/nesbox/TIC-80/issues/2059) que embutir compiladores de Go, Rust ou D está fora do escopo do projeto. Por isso o `feat/rust`, que chama o `rustc` do seu PC, fica no fork.
- **O endereço 0 atrapalha.** O Rust trata o endereço 0 como ponteiro nulo, e a RAM do TIC-80 começa ali. O template reserva os primeiros 96 KB e pede `read_volatile` e `write_volatile`. Mudar o mapa de memória só para o Rust teve a [oposição do joshgoebel](https://github.com/nesbox/TIC-80/issues/1784) em 2022.
- **O Rust novo quebrou o template.** A [#2953](https://github.com/nesbox/TIC-80/issues/2953), aberta desde junho, mostra o mesmo `undefined symbol` que o protótipo encontrou. O conserto é `-Clink-arg=--allow-undefined` ou `#[link(wasm_import_module = "env")]`.
- **Desempenho.** No PC, o WASM roda no wasm3, que é um interpretador. Em 9 de dezembro o nesbox abriu a [#3275](https://github.com/nesbox/TIC-80/issues/3275) para rodar o WASM no motor do próprio navegador, cerca de 10 vezes mais rápido num cart pesado, só na versão web.
- **Rust dentro do código do TIC-80.** Não achei nenhuma conversa sobre isso, nem sobre o Rhai. A build já pede Ruby para compilar o mruby, então exigir outra ferramenta tem precedente. O difícil é compilar Rust para todas as plataformas do oficial, do Android ao 3DS.

## Rhai

O Rhai é um crate Rust compilado em biblioteca estática e ligado ao núcleo em C. Está pronto desde 30 de dezembro; o que ele faz está no [CHANGELOG](CHANGELOG.md#rhai-3012).

São duas metades: `src/api/rhai.c` fala com o TIC-80, e `src/api/rhai/` (o crate) cuida do motor. O C passa uma tabela de funções (`cls`, `pix`, `spr`...) para o Rust, então o crate não precisa conhecer as structs do TIC-80.

O que foi escolhido ao fazer:

- **As variáveis do cart valem em todas as funções.** No Rhai puro, uma função não enxerga as variáveis de fora, e quem vem do Lua ou do JS tropeça na primeira linha. Aqui o código de fora das funções roda uma instrução por vez, e cada variável vira um valor compartilhado que as funções acham pelo nome. Constantes continuam constantes.
- **`import` abre qualquer arquivo do cart**, em Rhai ou em outra linguagem. Não há `require`: em Rhai, uma função guardada num objeto recebe o objeto como primeiro argumento, então `m.f(1)` não chamaria o mesmo que nas outras.
- **Uma operação vale 3/5 de instrução do Lua no clock.** Em dez códigos iguais nas duas, a razão foi de 0,33 a 1,33.
- **O fundo da pilha é medido, não suposto.** Cada chamada do Rhai gasta uns 5 KB de pilha do C, então o limite depende do sistema: em 8 MB cabem umas 1500 chamadas, e o programa do Windows passou a pedir 8 MB.
- **A versão do Rhai é fixa** (1.28.0), porque a ponte usa partes internas dele, que podem mudar em qualquer versão.
- **Mais rápido, depois:** o Rhai 1.28 traz uma opção de bytecode, ainda nova. Se ela firmar, dá para trocar o interpretador sem mudar os carts.

O que já se sabia antes:

- **Velocidade:** de 8 a 13 vezes mais lento que o Lua, conforme o teste. Encher a tela pixel a pixel leva 11 ms dos 16,7 ms do quadro. Serve para lógica de jogo, não para efeito por pixel.
- **Tamanho:** 2,2 MB a mais no binário.
- **Build:** passa a exigir cargo, por isso fica desligado por padrão (`-DBUILD_WITH_RHAI=ON`), fora até do `BUILD_WITH_ALL`. Os programas de Linux, Windows e Mac dos lançamentos ligam a opção.
- **Plataformas:** começa em Linux, Windows e macOS. Web e Android pedem um alvo Rust a mais; 3DS e Switch ficam de fora.

### Desempenho

O Rhai fica no plano. Para ver o que o deixaria mais rápido, rodei os mesmos três testes no Lua 5.3 e no Rhai 1.27, fora do TIC-80:

| Teste | Lua 5.3 | Rhai | Rhai / Lua |
| --- | --- | --- | --- |
| Laço de 1 milhão de voltas | 16 ms | 168 ms | 10× |
| Mover 1.000 coelhos | 0,07 ms | 0,83 ms | 12× |
| Plasma, 32.640 chamadas de `pix` | 1,4 ms | 7,7 ms | 5,5× |

No plasma, o `pix` do Lua era uma função Lua e o do Rhai, nativa, o que favorece o Rhai.

- **Opções de compilação não ajudam.** A otimização `Full` e o modo `unchecked` mudaram menos de 5%, dentro do ruído da medida.
- **O que ajuda é tirar o trabalho pesado do script.** Lote na vVPU e desenho em lote rodam em C: mover 10 mil pontos leva 0,003 ms.
- **Com o clock do fork, sobra tempo.** O Rhai faz de 35 a 62 milhões de operações por segundo nesta máquina, e o orçamento de um quadro a 3,58 MHz cabe em 1 a 4 ms. O contador de operações, que o clock usa, custa de 4% a 10%.

## vVPU (vetores N-dimensionais)

A vVPU é um conjunto de operações em C que trabalha em **lotes**: o cart entrega milhares de vetores numa chamada só. É o lote que dá o ganho, e não o objeto de vetor em si.

Medido no protótipo, movendo 10 mil pontos 2D em Lua dentro do TIC-80:

| Como o cart faz | Tempo |
| --- | --- |
| Números soltos em tabelas | 0,40 ms |
| Um objeto por ponto, `p = p + v * dt` | 2,5 ms |
| Um lote na vVPU, `P:madd(V, dt)` | 0,003 ms |

Um objeto por ponto sai 6 vezes mais caro que número solto, porque cada conta cria lixo de memória. Para poucos vetores (jogador, câmera, inimigos) isso não pesa e o código fica bem mais limpo.

### Um tipo só

Todo objeto é um lote: `count` vetores de `dim` componentes, em `float` de 32 bits. Vetor comum é um lote de 1. Matriz é um lote cujas linhas são os vetores, então girar um modelo 3D inteiro é `modelo * rotacao`, sem tipo novo.

A primeira leva de operações:

- **Conta:** soma, subtração, multiplicação, divisão, mínimo, máximo, piso.
- **No lugar, sem criar objeto:** `madd`, `lerp`, `wrap` (dá a volta na tela), `clamp`.
- **Geometria:** produto escalar, produto vetorial, comprimento, distância, normalizar, vezes matriz.

O produto vetorial em N dimensões do seu [VMSL](https://github.com/pessoa736/VectorAndMatrixSystemLua) entra depois, com eliminação no lugar de cofatores, que crescem em fatorial.

### Cada linguagem do seu jeito

| Linguagem | Criar | Operar |
| --- | --- | --- |
| Lua | `vec(1, 2, 3)`, userdata com metatable | `a + b * 2`, `a:dot(b)`, `a.x`, `a[1]` |
| JS | `new Vec(1, 2, 3)`, por cima de `Float32Array` | `a.add(b).mul(2)`, porque JS não redefine operador |
| TypeScript | igual ao JS, com `Vec<3>` no `tic80.d.ts` | o tipo acusa dimensão errada no editor |
| Rhai | `vec([1.0, 2.0])`, tipo nativo registrado | `a + b * 2.0`, `a.x` |
| Rust | `V([1.0, 2.0])`, struct `V<const N: usize>` | `a + b * 2.0`, compilado no WASM; lotes vão para a vVPU |

### Funções que recebem vetor

Um vetor no lugar de um par `x, y` ocupa as duas posições. Essa regra única cobre as funções de desenho e de mapa, sem reescrever nenhuma:

```
line(a, b, 12)            -- line(a.x, a.y, b.x, b.y, 12)
tri(a, b, c, 3)
rect(pos, tamanho, 11)
pix(particulas, 12)       -- lote: desenha todas
```

Vetor com mais de duas dimensões entra só com as duas primeiras. Já rodou em Lua e em Rhai. Desenhar 10 mil pixels em lote leva 0,03 ms em C, contra 0,4 ms chamando `pix` um a um. Em sprite o ganho é pequeno, porque quem pesa é o desenho.

### Memória própria

A vVPU ganha 64 KB só dela, logo depois dos 96 KB de RAM do TIC-80, de `0x18000` a `0x27FFF`. Era a sua ideia, e é a melhor das duas:

|  | Registradores na área livre | RAM própria de 64 KB |
| --- | --- | --- |
| Espaço para lotes | 10.588 bytes, uns 1.300 vetores 2D | 65.536 bytes, uns 8.000 vetores 2D |
| Conflito com o oficial | A área livre pode ganhar uso numa versão futura | Nenhum: fica fora dos 96 KB |
| Acesso | `peek` e `poke` | `peek`, `poke`, `memcpy` e a API |

Os primeiros 64 bytes dessa área são registradores, e o resto guarda os lotes. Com eles, as linguagens que ainda não têm a API usam a vVPU com `peek` e `poke`. Um vetor solto, como a posição do jogador, continua na memória da linguagem. Quando os 64 KB enchem, criar um lote dá erro, como nos consoles da época.

É o desenho do Super FX, o chip do Star Fox: ele vinha no cartucho com [32 ou 64 KB de RAM própria](https://en.wikipedia.org/wiki/Super_FX), desenhava nela e depois copiava para o vídeo. A vVPU também herda o clock dele, 10,7 MHz, explicado em [Hardware de console antigo](#hardware-de-console-antigo).

## Vários scripts num cart

Um cart passa a ter até 16 arquivos, em linguagens diferentes, e `require "nome"` é a única coisa nova que você usa. No protótipo já rodou um cart com Lua 5.3, Lua 5.5, TypeScript e Rust ao mesmo tempo, com o Lua chamando funções dos outros três.

![Cada linguagem roda na sua VM e todas usam a mesma RAM](img/varios-scripts.png)

*Vários scripts num cart: 4 arquivos, 3 VMs, 1 RAM.*

### Formato

O código continua num texto só, dividido por uma linha de comentário:

```
-- script: lua
local inimigo = require "inimigo"   -- mesma linguagem: módulo normal
local fisica  = require "fisica"    -- outra linguagem: chama pela ponte

function TIC()
  fisica.passo(1 / 60)
  inimigo.desenha()
end
-- @@@ file: inimigo.lua
...
-- @@@ file: fisica.rs
...
```

Manter um texto só evita mexer no formato do cart, no `.png` e no projeto em texto. E `@@@` já é o marcador de bookmark do TIC-80 oficial, então dá para pular de arquivo em arquivo antes mesmo de existirem abas.

### Regras

- **Quem manda é o arquivo principal.** Só ele tem `TIC`, `SCN`, `BDR` e `MENU`. Os outros expõem funções.
- **Uma VM por arquivo de outra linguagem**, aberta no primeiro `require`. Arquivo na mesma linguagem de quem chama é módulo comum, na mesma VM. Cart de um arquivo só roda como hoje.
- **Passam pela ponte:** número, booleano, texto e vetor da vVPU. Tabela e objeto não passam.
- **A linha do erro é a do cart**, seja qual for o arquivo.
- **Tudo cabe no cartão.** Os arquivos dividem o pedaço de código do cart (64 KB, 512 KB no PRO). A tela do cartão mostra quantos blocos de 1 KB cada um ocupa e recusa o que não couber.
- **Arquivo de dados não roda.** `.txt`, `.json` e `.csv` ficam no cart para serem lidos; o `require` de um deles dá erro.
- **Todos os `.rs` do cart viram um WASM só**, porque o cart tem um chunk binário.

Chamar Rust a partir do Lua custa 69 ns, e JS, 87 ns. Uma função do TIC-80 como `pix` custa 42 ns.

### Como exportar

O player oficial não conhece nada disso. O export “achata” o cart sempre que dá, e aí ele roda em qualquer TIC-80, inclusive no site:

| O cart usa | O export gera | Roda no oficial? |
| --- | --- | --- |
| Vários arquivos Lua | Um Lua só, com `package.preload` | Sim |
| Só TypeScript | Um cart `js` | Sim |
| Só Rust | Um cart `wasm` | Sim |
| Duas linguagens ou mais, Rhai ou Lua 5.5 | Player do seu fork | Não |

Desde 26/12, o jogo exportado leva o jogador do Ticotico, então todos os casos rodam. Achatar continua valendo para o cart que vai dentro dele.

## Projeto num repo git

O TIC-80 salva no disco ou na estante (`shelf`) da sua conta no tic80.com. O fork ganha um terceiro lugar: um repo git seu, no GitHub, no GitLab, no Codeberg ou num servidor próprio, com uma tela de git dentro do editor, no PC e no celular.

Quem faz o trabalho é a [libgit2](https://github.com/libgit2/libgit2), uma biblioteca em C que compila para Windows, macOS, Linux, Android e iOS. A licença dela, GPLv2 com exceção de linkagem, permite usá-la num programa MIT como o TIC-80. Só uma mudança dentro da própria libgit2 teria de ter o código publicado.

### Dentro do cart, ou numa pasta se você quiser

Por padrão, nada sai do arquivo do cart. Os scripts já são arquivos virtuais dentro dele (as linhas `-- @@@ file:`), e o git trata o cart como uma árvore de arquivos montada na memória: cada script e cada parte, como tiles, mapa e sons, vira um arquivo de texto no commit. A libgit2 consegue montar commit sem pasta no disco, e o repo local fica escondido na pasta do app. No celular, isso evita lidar com pastas.

A pasta de verdade é opcional: o comando `project <nome>` abre o cart como pasta, para quem quer editar os arquivos em outro programa. O formato dos arquivos é o mesmo nos dois casos.

### Vincular um cart

Uma linha no cabeçalho liga o cart ao repo. Ela vai junto no arquivo do cart, e para o TIC-80 oficial é só um comentário:

```lua
-- title: Meu jogo
-- script: lua
-- repo: https://github.com/pessoa736/meu-jogo
```

### A tela de git

A tela de git é um editor novo, ao lado dos de código, sprites, mapa, sons e música (ALT+7). Ela está pronta desde 25 de dezembro. As seis telas abaixo são do programa rodando, com um servidor de teste no lugar do GitHub, então o repo e o código são de mentira:

![A tela de git: as abas CHANGES, HISTORY, BRANCHES e CONFLICTS, a criação de um branch e o login com um código](img/git-telas.png)

- **CHANGES:** o que mudou desde o último commit, separado por parte do cart. Um tile alterado aparece como o próprio desenho. Embaixo ficam a mensagem e os botões PULL, COMMIT e PUSH.
- **HISTORY:** os commits, com autor e idade, e um botão para abrir uma versão antiga.
- **BRANCHES:** cada branch é outra linha de versões do cart, para tentar algo sem mexer no que funciona. A lista mostra os deste aparelho e os do servidor, e quantos commits cada um traria. SWITCH troca o cart pelo do branch, MERGE junta o branch no que está em uso, NEW cria um e DELETE apaga, primeiro daqui e, na segunda vez, do servidor.
- **CONFLICTS:** o que o PULL ou o MERGE não conseguiu juntar sozinho. Um tile em conflito aparece lado a lado, o seu e o do outro, e você escolhe um com KEEP. Linhas de código, fileiras do mapa e sons também.
- **Login:** quando o GitHub pergunta quem é, a tela mostra um código. Você digita esse código no site dele, no mesmo aparelho ou em outro, e o que esperava continua sozinho. Para os outros servidores, você cola um token.

Os comandos `git clone`, `git commit`, `git pull`, `git push`, `git branch`, `git switch` e `git merge` ficam no console, como atalho.

Seis escolhas que apareceram ao fazer:

- **COMMIT e PULL também salvam o arquivo do cart.** Sem isso, o arquivo ficava na versão de antes, e a próxima edição dele desfazia, sem avisar, o que o PULL trouxe.
- **O PULL pede um commit antes.** Ele junta duas versões guardadas, então nada que você ainda não guardou corre risco.
- **O branch em uso é o que o site abre.** O GitHub chama o branch de um repo novo de `main`, mas outros servidores, e quem mudou essa opção, usam `master` ou outro nome. O servidor diz qual é em cada PULL e PUSH, e o Ticotico usa esse. No começo ele mandava sempre para a `main`, e num repo que abre na `master` o cart não aparecia na página.
- **O módulo compilado de um cart em C não vai para o repo**, só a fonte: o PC compila de novo.
- **O login com código não usa nenhum segredo.** O Ticotico é um app OAuth registrado na sua conta do GitHub, que precisa do *device flow* ligado. O que vai no programa é só o *Client ID*, que é público ([documentação do GitHub](https://docs.github.com/en/apps/oauth-apps/building-oauth-apps/authorizing-oauth-apps)).
- **Ele pede o menos que o GitHub deixa.** O Ticotico olha se qualquer um pode ler o repo do cart: se pode, pede para escrever só em repos públicos; se não, também nos privados. Um app OAuth não consegue pedir um repo só ([lista de permissões](https://docs.github.com/en/apps/oauth-apps/building-oauth-apps/scopes-for-oauth-apps)). Quem quer esse limite cria um token para aquele repo e usa o botão TOKEN.

O GitLab tem o mesmo fluxo, ligado desde a versão 17.3 ([documentação do GitLab](https://docs.gitlab.com/api/oauth2/)). Ele pede outro app, registrado lá, e um token que vence em 2 horas, então fica para quando fizer falta.

### A pasta do projeto

O comando `project` põe o cart numa pasta de texto, que também abre no VS Code:

```text
meu-jogo/
  main.lua       cabeçalho e código principal
  inimigo.lua    um arquivo por script
  assets/
    tiles.txt    um tile por linha
    map.txt      uma fileira do mapa por linha
```

Escolhas que apareceram ao fazer (30 de dezembro):

- **A pasta é o cart aberto, não uma cópia.** CTRL+S escreve nela, e o que outro programa muda recarrega aqui.
- **Só sai da pasta o que veio do cart.** Um arquivo que outro programa criou, ou que não é de cart, fica.
- **Um conflito do git para tudo:** a pasta não é lida nem escrita até você terminar o merge.
- **A tela de git continua com o repo dela, escondido.** Usar os dois no mesmo cart confunde, então a wiki manda escolher um.
- **O módulo compilado de C e Rust fica na pasta**, para rodar onde não há compilador, mas fora do git.

Testei o formato com o `quest`, uma demo do TIC-80, em dois clones do mesmo repo:

- **Nada se perde.** O cart virou pasta, subiu para o repo e voltou idêntico.
- **O git junta sozinho.** Um clone mudou um sprite, o outro mudou código e mapa, e o `git pull` trouxe tudo. Com o `.tic` direto no repo, o mesmo caso dá conflito, e você só pode ficar com um dos lados.
- **Tiles vizinhos também juntam**, se houver uma linha em branco entre eles no arquivo. Sem ela, deu conflito.

Depois, a tela e a libgit2 passaram pelo mesmo teste no programa inteiro, com dois "aparelhos" e um servidor `https`: um mudou o código, o outro um tile, e o PULL juntou. Quando os dois mudaram o mesmo tile, ele foi para a aba CONFLICTS. Falta repetir com um celular de verdade e o GitHub.

### Cuidados

- **Arquivo em conflito não abre.** O TIC-80 atual abre um projeto com marcas de conflito sem avisar e perde os tiles dali para baixo: no teste, sobraram 7 de 181. O fork manda para a aba CONFLICTS.
- **Projeto baixado não roda nada sozinho.** Um cart Rust clonado não compila sem você pedir. Nenhum cart chega à máquina de verdade: não há `os` nem `io` do sistema, e o `require` não lê arquivos do disco.
- **Sem login, o PUSH mostra o código e espera, sem travar o editor.** Nenhuma senha passa por aqui.
- **O login fica no aparelho**, na mesma pasta em que o TIC-80 guarda o do tic80.com, em `.local/git.txt`, como texto que só o seu usuário lê. Ele só é mandado para o servidor dele, e SIGN OUT o apaga dali.
- **Na web, não.** A libgit2 não tem versão para navegador, e o GitHub não libera o git para páginas da web: seria preciso um servidor no meio.

**Já dá para usar git hoje**, sem a patch: compile com [`-DBUILD_PRO=On`](https://github.com/nesbox/TIC-80#pro-features), salve com `save jogo.lua` e faça o commit no terminal. Fica tudo num arquivo só, sem a linha em branco entre os tiles.

## Lua 5.5

O Lua 5.5.1 entra ao lado do 5.3, escolhido por uma linha no cabeçalho do cart:

```lua
-- script: lua
-- lua: 5.5
```

Sem a linha `lua:`, o cart roda no 5.3, como no oficial. Trocar o 5.3 já foi tentado no oficial e recusado em 9 de dezembro: [219 carts do catálogo quebraram](https://github.com/nesbox/TIC-80/pull/3200), e o `math.random` com semente passa a dar outros números. Ao fechar a [#1126](https://github.com/nesbox/TIC-80/issues/1126), o autor deixou aberta a opção de um runtime separado e opcional. Na mesma issue, em 2024, um membro do projeto sugeriu justamente uma linha `-- lua: 5.4`.

Os dois rodaram no mesmo binário e no mesmo cart, um chamando o outro. O truque é compilar o Lua 5.5 e o binding num arquivo só (`onelua.c`), com todos os símbolos `static`, para não bater com os do 5.3.

- **Custo:** 350 KB a mais no binário.
- **Ganho:** cerca de 20% mais rápido desenhando a tela pixel a pixel (1,0 ms contra 1,3 ms por quadro).
- **No seu fork:** cart novo já nasce com `-- lua: 5.5`. Seus carts do fork antigo, que eram 5.4, precisam ganhar essa linha.

O `os` e o `io` do código antigo não voltam, porque davam acesso à máquina. No lugar, o fork tem um `io` que só lê os arquivos do próprio cart e um `os` que só dá o relógio. O Forth saiu das builds oficiais porque [dava ao cart acesso à memória do computador](https://github.com/nesbox/TIC-80/pull/3133); pelo mesmo motivo, o `require` do fork não roda mais `.lua` do disco. Essa correção fica só no fork.

## Sugestões, tipos e checagem no editor

Quem roda o TypeScript é o Sucrase, que só apaga o que é tipo e não confere nada. Por isso o editor ganhou três coisas, sempre com o desempenho em primeiro lugar. As três estão prontas (veja o [CHANGELOG](CHANGELOG.md#sugestões-e-tipos-no-editor)).

**Caixa de sugestões.** Enquanto se digita, uma caixa pequena, de poucas linhas e logo abaixo do cursor, sugere funções da API com os parâmetros, variáveis e funções do cart, o que vem dos arquivos do `require` e as palavras-chave. A lista sai de um índice do cart, refeito no máximo a cada 10 ticks e só quando o texto muda (uns 2 ms num cart de 64 KB). Abre com duas letras ou um ponto, ou com Ctrl+Space; Tab ou Enter aceitam, Esc fecha. Nos carts com mais de 12 KB, isso acontece numa thread.

Depois de um ponto, a caixa só mostra o que sabe daquele objeto. Uma leitura única do cart monta um grafo: cada tabela, classe, função e variável é um nó, com os campos que o código põe nele, e cada atribuição, chamada ou `setmetatable` é uma ligação para o nó de onde o valor veio. Não é um compilador, e quando não sabe, não sugere nada: uma lista errada atrapalha mais do que nenhuma. Quem quer a lista inteira aperta Ctrl+Space.

**Cor de tipo.** Nomes de tipo ganham uma cor nova no tema do editor: a cor 11 da paleta, o ciano claro. Dá para escrever o tipo na variável, no TypeScript, ou em comentário: `---@type number` no Lua, como o LuaLS lê, e `/** @type {number} */` no JS.

**Checagem.** O TypeScript é conferido por inteiro, com o compilador do TypeScript (que o comando `install typescript` baixa: embutido, ele poria 1,7 MB no programa e em cada jogo exportado) numa thread própria, depois de uma pausa na digitação, e os erros aparecem na margem. O nível de cada alerta vem de uma linha de metadata, como num eslint: `-- check: unused=warn, implicit-any=off`. Quando o LuaLS está instalado no PC, o editor conversa com ele e confere o Lua do mesmo jeito, passando os arquivos do cart como documentos em memória; outro language server entraria pelo mesmo caminho. O LuaLS não conhece o TIC-80, então o editor diz a ele a versão do Lua do cart e passa os tipos da API; sem isso, cada `cls` viraria um aviso. No celular, a checagem completa fica desligada por padrão.

## Hardware de console antigo

O fork ganha clock, com os números da época do Super Nintendo. O TIC-80 hoje não tem nada parecido.

### O TIC-80 hoje

Ele não tem vCPU nem vGPU. O código do cart roda direto no processador do aparelho, sem limite de velocidade, e o desenho é feito por funções em C que escrevem na VRAM, os primeiros 16 KB da RAM. Os limites que existem são de tela, cores, memória, som e 60 quadros por segundo.

O oficial não quer limite de CPU. Em 6 de dezembro o nesbox fechou a [#2059](https://github.com/nesbox/TIC-80/issues/2059) e a [#1788](https://github.com/nesbox/TIC-80/issues/1788), e dois dias depois explicou que não quer restringir ainda mais os autores. O clock fica só no fork.

### Os números da época

| Chip | Onde | Clock | Ciclos por quadro, a 60 Hz |
| --- | --- | --- | --- |
| Ricoh 5A22 | CPU do Super Nintendo | 3,58 MHz | 59.667 |
| Motorola 68000 | CPU do Mega Drive | 7,6 MHz | 126.667 |
| Super FX e SA-1 | Chips no cartucho do Super Nintendo | 10,7 MHz | 178.333 |
| Super FX revisado | Chip no cartucho do Super Nintendo | 21 MHz | 350.000 |

Fontes: Wikipedia, páginas do [Super Nintendo](https://en.wikipedia.org/wiki/Super_Nintendo_Entertainment_System), do [Mega Drive](https://en.wikipedia.org/wiki/Sega_Genesis) e do [Super FX](https://en.wikipedia.org/wiki/Super_FX).

### A proposta

- **vCPU de 3,58 MHz, como o Super Nintendo.** Cada instrução da VM conta um ciclo, então um quadro tem 59.667 instruções. Num teste de 2023 publicado na [#2059](https://github.com/nesbox/TIC-80/issues/2059), com os 10 carts mais bem avaliados do site, 8 ficaram abaixo de 3 milhões de instruções por segundo na média. Só o fps80 (59 milhões) e o demake do Super Meat Boy (8 milhões) passaram.
- **vVPU de 10,7 MHz, como o Super FX.** Cada conta num componente custa um ciclo: mover 10 mil pontos 2D gasta 40 mil dos 178.333 ciclos do quadro.
- **Passou do limite, o jogo fica lento.** O quadro seguinte é pulado, como a lentidão do Super Nintendo com muitos inimigos na tela. Nada trava nem dá erro.
- **Só vale com a linha `-- clock: 3.58`.** Cart novo do fork já nasce com ela. Sem a linha, o cart roda solto como no oficial, então o fps80 e os outros carts do site continuam iguais.

No PC de teste, o Lua 5.3 executa uns 300 milhões de instruções por segundo, então o clock de 3,58 MHz usa pouco mais de 1% dele. Sobra folga para aparelhos fracos. Contar pixels desenhados por quadro, como faria uma vGPU, foi ideia do joshgoebel na [#1788](https://github.com/nesbox/TIC-80/issues/1788) e fica para depois.

### Como cada linguagem conta

- **Lua 5.3 e 5.5**, e o que roda em cima dele (Fennel, MoonScript e YueScript): o contador de instruções que o próprio Lua oferece.
- **Rhai:** o contador de operações dele, em que cada uma vale 3/5 de uma instrução do Lua. Em dez códigos iguais, a razão medida foi de 0,33 a 1,33.
- **JS e TypeScript:** o QuickJS chama uma função de tempos em tempos, então a conta é aproximada.
- **C, Rust e WASM:** o contador entra numa cópia do módulo, na hora de rodar. Assim o cart não cresce, continua igual no TIC-80, e um WASM importado pronto também conta. Medido em sete programas iguais, o C gastou de metade a 2,3 vezes os ciclos do Lua, perto do mesmo na média, então uma instrução vale um ciclo sem nenhum peso.
- **As outras linguagens** começam sem clock. Nelas, a linha `clock:` é ignorada, com um aviso no console.

## C: interpretado ou compilado

Pedido em 21 de dezembro. Havia dois caminhos:

- **Interpretado dentro do TIC-80**, com a [PicoC](https://github.com/jpoirier/picoc) (licença BSD de 3 cláusulas, cerca de 3.500 linhas de C). Roda em todo lugar, celular e web inclusive, sem instalar nada. Dela sai o que chega à máquina (arquivos do `stdio`, `system`). É um C quase completo e uns 35 vezes mais lento que o Lua; a PicoC não recebe commit desde 2022.
- **Compilado pelo `clang` do PC para WASM**, como o Rust, e usando a mesma máquina: hash da fonte, compilador chamado sem shell, saída no console, chunk binário. É C de verdade e rápido, e o cart exportado roda em qualquer TIC-80. Só compila no PC com `clang` e `wasm-ld`; no celular, o cart roda o WASM que veio junto.

Medido em 21 de dezembro, neste PC, com os mesmos dois testes em cada linguagem (o melhor de três):

| | `fib(30)` recursivo | Tela inteira escrita 300 vezes | Contra o Lua 5.3 |
| --- | --- | --- | --- |
| C compilado, rodando no wasm3 do TIC-80 | 0,027 s | 0,053 s | 2 a 4 vezes mais rápido |
| Lua 5.5 | 0,045 s | 0,173 s | 1,2 a 1,3 vez mais rápido |
| Lua 5.3 | 0,060 s | 0,215 s | – |
| JS (QuickJS) | 0,067 s | 0,362 s | 1,1 a 1,7 vez mais lento |
| C na PicoC | 1,972 s | 8,039 s | 33 a 37 vezes mais lento |

Na PicoC, passar uma vez por todos os pixels da tela leva 27 ms, mais que um quadro inteiro (16,7 ms). Ela também travou num `fib` escrito com `?:`. Foi escolhido o caminho compilado, e já está pronto (ver o [CHANGELOG](CHANGELOG.md)).

## Identidade

Planejada em 26 de dezembro, a partir do seu pedido: cart de início sem o mascote do TIC-80, "baseado no TIC-80" na abertura, o nome certo em todo lugar e uma cara própria.

![Hoje, e os dois esboços: a abertura em cima e o cart novo embaixo](img/identidade.png)

São telas do programa rodando, com a paleta TICOTICO e a letra dele. A coluna da esquerda é o que aparece hoje; as outras são carts de esboço.

- **Mascote:** um tico-tico de 16x16, o tamanho do mascote atual, com a cabeça listrada e a nuca ferrugem do pássaro de verdade. O A fica de lado e pousa no nome. O B olha de frente e cabe melhor num ícone quadrado. Recomendo o A: a silhueta se reconhece até pequena.
- **Marca:** o nome em vermelho, a cor principal da paleta, com as quatro listras (vermelho, coral, laranja e amarelo desbotado). As listras podem se repetir no ícone, no README e na wiki.
- **Abertura:** a tela pisca como hoje, as listras entram, o pássaro pousa no fim do nome e aparece `based on TIC-80`. Cabe nos dois segundos que a abertura já dura.
- **Som:** o toque de hoje vem do TIC-80. Um próprio, curto, imitando o canto do tico-tico, troca só um efeito do `config.js`.

### O que muda de nome e o que fica

| Parte | Vira Ticotico | Motivo |
| --- | --- | --- |
| Janela, menus, console, `help`, executável, ícones, app do Android | Sim | É o que você vê |
| Pasta dos carts e da configuração | Sim, copiando a antiga | Era a mesma do TIC-80, e um mexia na configuração do outro |
| Aviso de versão nova | Sim | O do TIC-80 anunciaria uma versão que não é a sua |
| Conteúdo do arquivo do cart (`.tico` ou `.tic`), `TIC()`, `tic80.h`, `tic80.d.ts`, `tic80.rs`, `TIC80_*` | Não | Trocar quebraria carts e projetos que já existem |
| SURF e login do site | Não | São do tic80.com de verdade |
| `LICENSE`, avisos de copyright nos arquivos, lista de créditos | Não | A licença MIT exige; o seu nome entra ao lado |

Duas trocas podem fazer alguém achar que perdeu carts, e por isso vão com cuidado: a pasta (copiar, nunca mover) e o id do Android (o app novo instala ao lado do antigo).

## README e wiki

O README do `master` ainda é o do TIC-80: manda baixar o TIC-80, comprar a versão PRO dele e entrar na comunidade dele. A wiki do Ticotico está ligada, mas sem nenhuma página.

**README**, em inglês e curto: a imagem da abertura; uma frase do que é e de onde vem; o que muda do TIC-80, numa tabela; downloads; os primeiros passos; como compilar; compatibilidade; créditos e licença. As instruções longas de compilação vão para a wiki.

**Wiki:** Home · Install · Files in a cart · TypeScript · C · Lua 5.5 · vVPU · Clock · Git · Editor checks · Palette · MCP · Compatibility with TIC-80 · Reference. A última sai do próprio programa, com `export help`. O texto da wiki do TIC-80 não é copiado, porque ela não diz sob qual licença está; o que é igual ganha um link.

## Servidor MCP

[MCP](https://modelcontextprotocol.io) é o protocolo que o Claude e outros assistentes usam para chamar ferramentas de fora. Com ele, você pede "faz o inimigo pular" e o assistente edita o cart, roda e olha a tela antes de responder. Já existe um para o PICO-8, mas [ele só lê e analisa os arquivos](https://glama.ai/mcp/servers/@EBonura/pico8-mcp-server): a página dele não fala em rodar o jogo nem em ver a tela.

**Dentro do programa.** `ticotico --mcp` conversa pela entrada e pela saída padrão, sem janela, sem porta de rede e sem Python ou Node. A parte arriscada já funciona: os esboços acima saíram do estúdio inteiro rodando sem janela, com teclas de mentira e a tela gravada.

| Ferramenta | O que faz |
| --- | --- |
| `cart_new`, `cart_open`, `cart_save` | Criar, abrir e salvar um `.tico` da pasta |
| `file_list`, `file_read`, `file_write` | Os arquivos de código e de dados do cart |
| `run` | Roda N quadros com botões, teclas ou mouse, e devolve a tela, o `trace`, o erro com a linha e o gasto do clock |
| `asset_read`, `asset_write` | Tiles, mapa, paleta e sons, no mesmo texto que o git usa; tiles também como imagem |
| `check` | Os problemas que o editor mostraria |
| `help` | A API e as teclas, direto do `help` |

**Cuidados**

- Só abre e salva dentro da pasta passada ao ligar. O cart continua sem acesso à máquina.
- Não faz `push` nem usa o seu login. Mandar para o GitHub continua sendo você, na tela de git.
- Guarda uma cópia antes de cada save.
- O protocolo mudou em 28 de julho: a [versão nova](https://modelcontextprotocol.io/specification/2026-07-28/changelog) tirou a apresentação inicial entre os dois lados. O servidor atende essa e a anterior, porque nem todo assistente troca ao mesmo tempo.
- A saída padrão só pode ter mensagens do protocolo, e o modo `--cli` escreve o console ali. No `--mcp`, o texto do console vai dentro das respostas.

Fica no PC. No Android e na web não há como um assistente abrir o programa assim.

## Celular

Em 29 e 30 de dezembro, dois esboços de telas próprias para o celular foram propostos e recusados. **Decidido: as telas ficam como estão**, iguais às do desktop, e o que entra são funções pequenas que deixam usar com uma mão só. A primeira: SHIFT, CTRL e ALT do teclado da tela ligam e desligam com um toque.

## Menu do jogo pelo código

Pedido em 29 de dezembro. Como ficou, e por quê:

- **O cart escolhe o número de cada item**, em vez de receber um. Assim `MENU(index)` compara com um número conhecido, um item muda sem mexer nos outros, e a linha `menu:` são só os itens 0, 1, 2...
- **Uma função só cria e muda** (`menuset`), com os valores num texto (`"OFF|ON"`). Lista ou tabela seria diferente em cada linguagem, e em C e Rust daria mais trabalho.
- **Mudar um valor não fecha o menu.** `MENU(index)` roda na memória do jogo pausado, para o cart guardar a escolha com `pmem` na hora.
- **Os valores não ficam guardados sozinhos.** Quem decide o que vai para o `pmem` é o jogo.

## Wiki dentro do programa

- **Uma origem só.** As páginas são arquivos `.md` em `wiki/`, e a Build as põe no programa como já faz com os demos. A ordem e os grupos vêm do `_Sidebar.md`, o mesmo que o GitHub usa
- **Só o markdown que as páginas usam:** títulos, listas, tabelas, código, links e `<br>`. Sem imagens, que pesariam no programa e não cabem em 240x136
- **Tabela larga vira blocos.** A que cabe nas 40 letras fica em colunas; nas outras, que são a maioria, vem a primeira célula de cada linha e o resto embaixo
- **RUN só em cart inteiro,** com a linha `script:` e o `TIC`. Um trecho solto daria erro, e ali só existe o COPY
- **RUN nunca apaga trabalho:** pergunta se o cart mudou, também num cart que ainda não tem nome

## Ordem de trabalho

A ordem do que falta, com as tarefas, está no [ROADMAP.md](ROADMAP.md#ordem); o que já foi feito, no [CHANGELOG.md](CHANGELOG.md). Esta é de 26 de dezembro:

1. **Nome e identidade primeiro.** O README, a wiki e as imagens mostram o programa, então fazer antes evita refazer. E quanto mais cedo a pasta e a assinatura do Android mudarem, menos carts precisam ser levados de um lugar para o outro.
2. **As pequenas melhorias**, porque custam pouco e você usa todo dia.
3. **README e wiki.**
4. **Servidor MCP.** Antes do Rust, porque ajuda a fazer e a testar o resto.
5. **O resto da qualidade de vida**, com a exportação usando o jogador próprio.
6. **Rust**, com a vVPU e o contador de ciclos dele e do C.
7. **Editor, pasta do git, Rhai e a revisão do `help`.** O Rhai fica por último entre as linguagens porque nada depende dele, e o `help` fecha os textos.
8. **A wiki dentro do Ticotico** (pedida em 29 de dezembro), no fim, porque mostra os textos que as outras etapas ainda vão mudar.

## Contribuir com o oficial

Contribuir é simples: issue para bug ou ideia, PR para código, e a palavra final é do nesbox. Pelo que ele aceitou e recusou neste mês, passa o PR pequeno, com teste, que não muda os carts que já existem.

### Regras escritas

| Documento | O que diz |
| --- | --- |
| [Código de conduta](https://github.com/nesbox/TIC-80/blob/main/CODE_OF_CONDUCT.md) | Contributor Covenant 1.4: respeito, sem assédio, ataque pessoal ou dado pessoal de outra pessoa. Os mantenedores podem recusar contribuições e banir quem não seguir |
| [Diretrizes da comunidade](https://github.com/nesbox/TIC-80/blob/main/CommunityGuidelines.md) | Para jogos: nada só para adultos, violência e palavrão no máximo leves, nenhum dado pessoal |
| [Segurança](https://github.com/nesbox/TIC-80/blob/main/SECURITY.md) | Falha comum vai numa issue; falha grave, por e-mail |
| [Licença MIT](https://github.com/nesbox/TIC-80/blob/main/LICENSE) | Pode copiar, mudar, distribuir e vender, mantendo o aviso de copyright e a licença |
| [README](https://github.com/nesbox/TIC-80#pro-version) | Quem não pode pagar a versão PRO pode compilá-la com `-DBUILD_PRO=On` |
| [Assinatura de código](https://github.com/nesbox/TIC-80/blob/main/CODE_SIGNING_POLICY.md) | Só o `.exe` gerado no CI do oficial é assinado; os do seu fork não serão |

### Como os PRs entram

- **Funcionalidade grande começa por issue.** O próprio nesbox abre issue para acompanhar trabalho, como a [#3275](https://github.com/nesbox/TIC-80/issues/3275), e fecha pedidos com uma linha de motivo.
- **Um assunto por PR, com teste.** Os commits do oficial seguem o formato `área: o que muda (#issue)`, com áreas como `core:`, `studio:` e `wasm:`.
- **Mudança em runtime passa pelo catálogo do site.** O PR do Lua 5.4 caiu porque 219 de 4164 carts quebraram.
- **Commits feitos com IA já entraram.** Vários de dezembro trazem `Co-authored-by: Claude Opus 5.5`, e o próprio nesbox usa o Claude Code. O PR precisa estar certo e testado do mesmo jeito.

### O que já foi recusado

Não vale mandar PR disto: arquivos ou abas no cart ([#569](https://github.com/nesbox/TIC-80/issues/569) e [#2639](https://github.com/nesbox/TIC-80/issues/2639)), troca do Lua 5.3 ([#3200](https://github.com/nesbox/TIC-80/pull/3200)), limite de CPU ou RAM ([#2059](https://github.com/nesbox/TIC-80/issues/2059)) e compilador dentro do TIC-80 ([#1849](https://github.com/nesbox/TIC-80/issues/1849)).

### Pronto para PR

O CI do oficial confere isto em todo PR:

- [ ] `clang-format` 20.1.6 nos arquivos alterados
- [ ] `clang-tidy` 20.1.0
- [ ] Compila sem nenhum aviso (`-Wall -Wextra -Werror`)
- [ ] `ctest` passa com `-DBUILD_TESTS=ON`

Linguagem nova ainda precisa disto. A base é o [PR do Gravity](https://github.com/nesbox/TIC-80/pull/3083), mais o teste de conformidade, que veio depois:

- [ ] `src/api/<lang>.c`, `cmake/<lang>.cmake` e o registro em `src/script.c`
- [ ] Cart de demonstração e bunnymark em `demos/`
- [ ] Teste em `tests/conformance/probes/`
- [ ] Nome nas listas de `build.yml`, `assets.sh`, `package.sh` e `check-export-stubs.sh`

## Decisões

Decididas em 20 de dezembro:

- **O Rhai fica.**
- **A vVPU tem RAM própria**, de 64 KB.
- **A versão do Lua vem da linha `-- lua: 5.5`.** Sem ela, o cart fica no 5.3.
- **O git funciona no PC e no celular**, com tela própria no editor.
- **O LuaRocks sai do plano.**
- **O fork se chama `TIC-80`.** O nome igual ao do oficial consertou o CI de 3DS e Switch, que procurava uma pasta com esse nome. Em 25 de dezembro o caminho deixou de ser fixo, para o Ticotico poder ter o nome dele.

Decididas depois:

- **Os clocks são 3,58 MHz para a CPU e 10,7 MHz para a vVPU** (21/12), os números do Super Nintendo e do Super FX.
- **O Ticotico é um app OAuth no GitHub** (decidido em 21/12, registrado em 25/12), na sua conta, para o login com código. Ele precisa do *device flow* ligado.
- **A correção do `require` fica só no fork** (21/12).
- **C entra compilado pelo `clang` do PC para WASM** (21/12), pelo mesmo caminho do Rust. Medido, é 2 a 4 vezes mais rápido que o Lua; a PicoC, interpretada, ficou uns 35 vezes mais lenta. Os números estão na seção [C: interpretado ou compilado](#c-interpretado-ou-compilado).
- **O fork vira Ticotico** (25/12), uma distribuição baseada no TIC-80, com repositório próprio e público. As features ficam nele; o pessoa736/TIC-80 fica só para sugerir correções.
