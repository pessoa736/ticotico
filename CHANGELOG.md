# Changelog do Ticotico

O que já está pronto, por etapa. O que falta está no [ROADMAP.md](ROADMAP.md); os motivos e as medidas, no [plano](plan.md). Os players de cada lançamento estão em [Releases](https://github.com/pessoa736/ticotico/releases), com as notas em inglês geradas pela Build; os de antes do nome novo, `fork-...`, ficaram [no TIC-80](https://github.com/pessoa736/TIC-80/releases).

Até 25 de dezembro de 2026, o Ticotico era o branch `fork` de pessoa736/TIC-80. É desse branch que as seções mais antigas falam.

Ao terminar uma tarefa do roadmap, ela vem para cá e sai de lá.

## Pronto

### Ticotico, o repositório novo (25/12)

- O branch `fork` virou o `master` de [pessoa736/ticotico](https://github.com/pessoa736/ticotico), com todo o histórico, a partir do commit `8f0a4a7e`. O pessoa736/TIC-80 fica só para sugerir correções ao oficial
- A Build roda no `master` e publica os pre-releases como `ticotico-<data>-<commit>`
- 3DS e Switch compilam num repositório de qualquer nome (o caminho `TIC-80` estava fixo em `cmake/gravity.cmake`)
- Repositório público, então a Build é de graça
- O download do firmware do Raspberry Pi é tentado de novo quando o servidor recusa um arquivo: uma recusa derrubava a Build e o pre-release

### Atalhos com uma mão no celular (30/12)

- No teclado da tela, um toque em SHIFT, CTRL ou ALT deixa a tecla ligada, e outro desliga. Segurar com um dedo e tocar com outro continua valendo
- A tecla solta quando o teclado some. Num jogo rodando, ela é a normal
- Vale no Android e na web. Falta conferir num celular de verdade

### Memória no F10 e o comando `news` (30/12)

- **F10 no jogo:** embaixo do clock, quanto da RAM, da VRAM e da memória dos vetores está em uso. RAM e VRAM são a parte que não está em zero; VEC é quanto dos 64 KB dos vetores está em uso depois da limpeza do Lua, o único que encerra o jogo quando enche. A opção do menu passou a se chamar CLOCK AND MEMORY
- **`news`:** o que a última versão trouxe, no console, com uma etiqueta NEW ou FIX em cada linha; `news all` mostra também as versões de antes. A lista é `HelpNews`, em `src/studio/helptext.c`, e cada mudança que a pessoa percebe ganha uma linha
- A memória da própria linguagem, como as tabelas do Lua, não entra no medidor

### Caixa de sugestões e checagem (30/12)

- **Os campos de cada objeto:** depois do ponto, a caixa mostra só o que aquele objeto tem, vindo da tabela, da classe ou da função que o fez, também de outro arquivo do cart. Antes ela sugeria qualquer campo em qualquer objeto ([issue 20](https://github.com/pessoa736/ticotico/issues/20)). Se o cart não diz nada do objeto, ela não abre; com CTRL+ESPAÇO, mostra todos os campos do cart. Vai mais fundo em Lua, JS e TypeScript; em Python, Ruby, C e Rust, pega os casos comuns
- **As bibliotecas da linguagem** entram na caixa com os parâmetros: `math.`, `string.`, `Math.`, os métodos de uma lista e os de um texto. Um teste pergunta a cada linguagem se o nome existe mesmo num cart
- **Checagem com a API inteira:** nada mais entra como `any`. Os tipos têm uma fonte só para cada linguagem, os arquivos de `templates/typescript` e `templates/lua`
- **Sete níveis a mais** na linha `check:`: `undefined`, `fields`, `nil` (ou `null`), `types`, `unreachable`, `returns` e `fallthrough`
- **LuaLS de verdade:** testado com a versão 3.19.4. Ele não dizia nada do primeiro cart aberto, porque ainda estava carregando; agora diz
- **Segundo plano:** nos carts com mais de 12 KB, o índice da caixa é lido numa thread, e a digitação não espera por ele
- **Leitura mais rápida:** o índice de um cart de 64 KB é feito em 1,2 ms, contra 1,7 ms antes, com as mesmas sugestões ([PR 24](https://github.com/pessoa736/ticotico/pull/24))
- **`install typescript`** no console baixa o compilador que checa os tipos: 4 MB de rede e 10 MB no disco, uma vez só ([PR 25](https://github.com/pessoa736/ticotico/pull/25)). A versão é fixa, a 5.9.3, e o arquivo é conferido antes de ser guardado. Um cart em TypeScript mostra o comando enquanto o compilador não está lá

### Rhai (30/12)

- **`new rhai`:** carts em [Rhai](https://rhai.rs) 1.28, uma linguagem pequena feita em Rust ([PR 28](https://github.com/pessoa736/ticotico/pull/28)). A API do TIC-80 está toda lá, e a suíte de conformidade, com 143 usos, não achou diferença para o Lua
- As variáveis do cart são vistas e mudadas dentro de qualquer função, o que no Rhai puro não acontece
- `import "arquivo" as f` abre outro arquivo do cart, em Rhai ou em outra linguagem, e as outras chamam funções do Rhai. `vec` usa a vVPU, com operadores
- O clock de 3,58 MHz conta as operações do Rhai: no mesmo laço pesado, ele pula 9 quadros e o Lua 10. A demo `particles` move 1000 faíscas a 60 quadros, com 59% do clock
- Uma função que se chama sem parar vira um erro do cart. Closures dentro de closures param em 16 níveis, porque o Rhai dobra a memória a cada um
- Os programas de Linux, Windows e Mac dos lançamentos vêm com ele, e crescem uns 2,2 MB, assim como cada jogo exportado. Quem compila liga com `-DBUILD_WITH_RHAI=ON` e precisa do cargo. A web, o Android e os consoles não têm, e `export html` avisa
- Conferido numa janela no Linux e no Windows (pelo Wine), e num jogo exportado para Linux. No Mac, só pelos testes do GitHub

### Vetores: `rotate` e `gettheta` (30/12)

- `a:rotate(ângulo)` devolve os vetores 2D girados em volta de 0, 0, e `a:gettheta()`, o ângulo deles. Em radianos, com 0 ao longo do x e crescendo no sentido horário na tela
- Vale em Lua, JS, TypeScript, C, Rust, Rhai e pelos registradores da vVPU (13 e 14)
- A caixa de sugestões mostra as funções dos vetores também em C, Rust e Rhai
- As definições do LuaLS e do TypeScript dizem que `len` é a magnitude

### Wiki dentro do Ticotico (30/12)

- `wiki` no console abre a wiki inteira numa tela do programa, sem internet. `wiki vvpu` ou `wiki spr` vai direto para a página ou para o que explica a palavra
- Está também no menu TICOTICO e, no editor de código, ALT+H abre no que a wiki diz do nome embaixo do cursor
- Lista de páginas, busca em todas ao digitar, links e o caminho de volta. ESC volta para onde estava. Funciona por teclado, mouse e toque
- Os exemplos têm as cores do editor. COPY leva o código para a área de transferência, e RUN roda os que são carts inteiros num cart novo, com uma pergunta antes se há algo não salvo
- As páginas ficam em `wiki/`, no `master`, e servem para o programa e para a wiki do GitHub. A referência é o texto do `export help`
- O programa do Linux cresceu uns 95 KB, então nenhuma versão fica sem ela
- Teste novo, `wiki-test`, que também falha se uma página tiver link para lugar nenhum. Falta ver a tela num celular de verdade, num Mac e na web

### `help` em páginas curtas (30/12)

- `help files` tinha virado um texto de umas 15 telas, com linhas que quebravam no meio. Agora são 11 páginas, uma por assunto: `files`, `project`, `editor`, `check`, `git`, `c`, `rust`, `rhai`, `clock`, `vpu` e `vpuregs`
- `help` sozinho mostra a lista delas, e o menu TICOTICO tem GUIDES, com todas
- `help spec` tem a vVPU e os dois clocks, e `help api` diz onde ler sobre arquivos e vetores
- As páginas entram no `export help`, e o servidor MCP entrega cada uma pelo nome. Um teste confere se o código delas cabe na largura do console

### Menu do jogo pelo código (30/12)

- **`menuset`, `menuget`, `menudel`, `menuopen` e `menuclose`**, iguais em todas as linguagens: o cart cria e muda os itens do GAME MENU enquanto roda ([PR 27](https://github.com/pessoa736/ticotico/pull/27)). O nome pode ter várias palavras, e um item pode ter valores (trocados com esquerda e direita), ficar dentro de outro ou aparecer desligado
- São até 64 itens, com ids de 0 a 63, na ordem do id. Mudar um valor chama `MENU(index)` com o menu ainda aberto; escolher um item comum volta ao jogo, como antes
- A linha `menu:` continua valendo, e o menu volta para ela quando o jogo recomeça
- Um toque ou clique no nome de um item com valores passa para o próximo, também em OPTIONS
- Exemplo: `demo` e depois `load menu`, um jogo com volume, dificuldade e cor no próprio menu
- Conferido no Linux, no estúdio e num jogo exportado, com teclado e por toque numa janela de celular. Falta ver na web e num celular de verdade

### O cart como pasta (30/12)

- **`project <pasta>`** guarda o cart numa pasta de arquivos de texto, no mesmo formato da tela de git: `main.lua`, um arquivo por script e `assets/` ([PR 26](https://github.com/pessoa736/ticotico/pull/26)). Sem o comando, tudo continua num `.tico` só
- A pasta é o cart aberto: CTRL+S escreve só o que mudou, e o que outro programa muda recarrega em cerca de um segundo. `load`, RECENT, `ticotico pasta` e `ticotico .` também a abrem
- Só sai da pasta o que veio do cart, e um arquivo com conflito do git não é lido nem sobrescrito. Testado com dois clones do git de verdade: um mudou um tile, o outro o código, e o `git pull` juntou com o cart aberto
- **Conserto:** na pergunta "quer recarregar?", o NÃO perdia o que não estava salvo, porque o cart recarregava por trás dela. O TIC-80 tem o mesmo erro

### Paleta própria (26/12)

- **TICOTICO**: 16 cores quentes puxadas pelo vermelho, com preto quase absoluto, branco e um amarelo desbotado. É a do estúdio, a dos carts de `new` em todas as linguagens e a dos modelos de `templates/`
- No editor de sprites, é a primeira do menu PALETTE. A SWEETIE 16, a de sempre, continua lá, logo depois
- Os carts antigos não mudam de cor. No formato `.tic`, "a paleta padrão" ainda quer dizer SWEETIE 16, aqui e no TIC-80, e um teste cuida disso
- As cores, de 0 a 15: `0b0709 5a0c1f d6141f f7961a efd48a bcbd4e 6f7d2e 15323c 8b3216 1f7480 ff6f4e 48b3c5 fdf9ef c9b8a3 8b7466 362528`

### Abertura, mascote e nome (26/12)

- **Abertura:** o tico-tico chega voando, pousa na última letra do nome grande e canta, sobre quatro listras, com a versão e `based on TIC-80`. Aparece e some aos poucos e dura 5,5 segundos; um clique, ENTER ou ESC pula, e `--skip` continua valendo. O console começa com as mesmas linhas
- **Cart de início:** o tico-tico no lugar do mascote do TIC-80 nos 18 carts de `new` e nos 5 de `templates/`. O código dos carts é o mesmo. O desenho não usa a cor 14, que é a transparente deles
- **Nome:** a janela, os menus, o `help` e o `--version` dizem Ticotico.
- **Versão própria:** a data do commit, como nos lançamentos. A do TIC-80 de base aparece no `help version` e no `--version`

### Carts `.tico` (26/12)

- Os carts são salvos como `.tico`. O conteúdo é o mesmo do `.tic`; só a extensão muda, e `save jogo.tic` ainda grava um `.tic` para abrir no TIC-80
- `load jogo` abre o `jogo.tico` ou, se não houver, o `jogo.tic`. Um `.tic` aberto continua sendo salvo como `.tic` até ser convertido
- **CONVERT:** `convert` faz o `.tico` do cart aberto, `convert jogo` o de um arquivo e `convert all` o de todos os `.tic` da pasta. No SURF, é o botão X. O `.tic` fica como estava, e um `.tico` que já existe não é substituído
- Continuam `.tic`, porque são procurados por esse nome: a configuração e os carts de início em `.local`, e o `cart.tic` dentro de um export html

### Ícones (26/12)

- O tico-tico em cima das listras, no amarelo desbotado, em Windows, macOS, Linux, Android, web, 3DS, Switch e Tanmatsu. Nos tamanhos pequenos, o pássaro aparece de perto. No Android 8 ou mais novo, o celular recorta o ícone no formato dele
- `tools/icons.py` desenha todos a partir dos pixels do pássaro. O ícone da janela e a marca do menu saem dos tiles do `config.js`
- A moldura dos carts `.png` tem as cores da paleta, o pássaro e `based on TIC-80`
- Na web, o fundo em volta do jogo é o preto da paleta, e a página e o app instalado se chamam Ticotico

### Pasta própria (26/12)

- No computador, os carts, a configuração e os logins do git ficam na pasta `Ticotico`, separada da do TIC-80: `%APPDATA%\Ticotico` no Windows, `~/Library/Application Support/Ticotico` no macOS e `~/.local/share/Ticotico` no Linux
- Na primeira abertura, a pasta do TIC-80 é copiada inteira, uma vez só, e nada nela muda. Depois disso, o que você salva num programa não aparece no outro. Se a cópia falhar, o Ticotico segue com a pasta antiga e tenta de novo na próxima abertura
- Na web e no Android, que já têm um espaço só deles, nada mudou. O Android troca junto com o id do app
- Um branch pode rodar os testes de Windows e macOS antes de ser juntado, pelo botão Run workflow da Build

### App do Android, aviso de versão nova e SURF (26/12)

- O app do Android se chama Ticotico, com o id `io.github.pessoa736.ticotico` e os carts na pasta `Ticotico`. Ele instala ao lado do antigo, que aparece como TIC-80: copie os carts pelo app Arquivos antes de desinstalar
- Uma chave fixa, no segredo `ANDROID_KEY` do repo, assina todas as versões, e daí em diante uma atualiza a outra sem apagar os carts. A Build confere o certificado
- O console avisa quando sai um lançamento mais novo do Ticotico, e um clique abre a página. A comparação é pela hora do commit; `CHECK_NEW_VERSION` desliga
- SURF, estante e login usam o `tic80.com`, e não mais o site de testes. Um login feito antes precisa ser refeito

### Pequenas melhorias de uso (26/12)

- **Substituir com CTRL+H**, ou no menu do editor: ENTER troca uma, SHIFT+ENTER troca todas, e um CTRL+Z desfaz tudo. Com linhas selecionadas, só troca dentro delas
- **Ir para a definição com ALT+D** ou CTRL+clique, também em outro arquivo do cart; ALT+D de novo volta. A busca lê o texto, então com nomes repetidos pode escolher outro lugar
- **O console lembra os comandos**, os últimos 100, em `.local/history.txt`. Um comando com senha no endereço não vai para o arquivo
- **RECENT**, no menu TICOTICO, com os 8 últimos carts. OPTIONS > OPEN LAST CART abre o último ao iniciar; vem desligada
- **As opções passam de uma versão para a outra.** Elas ficam numa pasta por versão, e toda atualização as perdia. Na web continua como era
- **Medidor do clock**, com F10 durante o jogo ou em OPTIONS > CLOCK METER: quanto do clock da CPU e da vVPU o pior quadro de cada meio segundo gastou, e os quadros por segundo. Não sai em print nem em vídeo
- Os botões de aparência do menu do editor foram para o submenu VIEW, porque o fim do menu saía da tela
- Conserto no Linux: fechar o programa logo depois de abrir podia dar falha de segmentação, na biblioteca de rede (`patches/naett-linux-exit.patch`)
- Os testes passaram no Linux, no Windows e no macOS. Nada disto foi aberto num celular

### Cópias, prévia de animação e `export` próprio (26/12)

Com estas três, a etapa 17 (qualidade de vida) terminou.

- **O que não foi salvo volta.** Se o programa cair, a bateria acabar ou a janela fechar no X, a próxima abertura oferece o cart de volta. O que está nos editores é guardado a cada 10 segundos em `.local/unsaved`
- **Os últimos 20 saves de cada cart** ficam em `.local/backup`: `backup` mostra a lista e `backup 3` abre o terceiro, sem mudar o arquivo até você salvar. O servidor MCP usa as mesmas cópias
- **Prévia de animação:** P no editor de sprites, ou o botão embaixo do desenho, toca o sprite escolhido e os seguintes enquanto você desenha. `,` e `.` mudam quantos quadros; com SHIFT, a velocidade, em ticks por quadro
- **O jogo exportado roda tudo o que roda aqui:** `export` win, linux, linuxarm, mac, macintel e html usam o jogador do último lançamento do Ticotico. No Windows e no Linux, o jogo para o próprio sistema sai sem internet. Só o `alone=1` do PRO segue com os jogadores do TIC-80
- Conferido: um cart em TypeScript que chama Lua 5.5 rodou exportado no navegador, no Windows (pelo Wine) e no Linux. Falta abrir um jogo exportado num Mac e usar as cópias num celular

### Rust (29/12)

- `// script: rust` num cart, compilado pelo `rustc` do PC para WASM, sem cargo e sem crates. `new rust` faz um cart de exemplo; arquivos `.rs` cabem num cart com vários arquivos, e o editor tem as cores e a lista de funções
- Precisa do Rust instalado e do alvo dele: `rustup target add wasm32-unknown-unknown`. Sem isso, como na web e no celular, o cart roda o WASM que veio junto
- Ctrl+R compila só se a fonte mudou, em uns 0,1 s e sem travar a tela. No `export`, o módulo sai otimizado e menor, em uns 0,5 s, e o cart exportado é um `wasm` que o TIC-80 também roda
- O erro do `rustc` aparece no console com a linha do cart, e um `panic!` diz a mensagem e a linha em vez de só parar
- `tic80.rs` traz a API, um alocador (então `Vec`, `String` e `format!` funcionam) e a vVPU: `Batch`, com operadores
- Um cart baixado não lê o computador ao compilar: `include!`, `env!`, `asm!`, `#[path]` e parecidos são recusados. A checagem foi comparada com o próprio `rustc` em 14 mil textos aleatórios
- O servidor MCP faz, confere e roda carts em Rust
- Um cart tem C ou Rust, não os dois, porque guarda um módulo só

### README (26/12)

- O [README](https://github.com/pessoa736/ticotico/blob/master/README.md) é o do Ticotico, em inglês e [em português](https://github.com/pessoa736/ticotico/blob/master/README.pt-BR.md): o que é, o que muda, onde baixar e os créditos ao TIC-80. O de antes era o do oficial, com os downloads e a loja dele
- Como compilar foi para o [BUILD.md](https://github.com/pessoa736/ticotico/blob/master/BUILD.md)
- Os lançamentos deixam de ser "pre-release", e os links de download do README apontam sempre para o mais novo

### Servidor MCP (26/12)

- `ticotico --mcp` atende o Claude, ou outro assistente que fale [MCP](https://modelcontextprotocol.io), sobre os carts de uma pasta: sem janela, sem porta de rede e sem instalar mais nada. Para ligar no Claude Code: `claude mcp add ticotico -- /caminho/do/ticotico --mcp`
- São 18 ferramentas: criar e listar carts, ler e mudar arquivos, tiles, mapa, paleta e sons, rodar, conferir o código, ler a ajuda e desfazer
- `run` aperta botões, teclas e mouse, e devolve imagens da tela, o `trace`, o erro com arquivo e linha e o uso do clock
- O editor aberto ao lado mostra cada save. Antes de cada um fica uma cópia em `.local/backup`, até 20 por cart
- Só entram os carts da pasta escolhida, e não há `git push`
- Um `TIC` que não volta em 20 segundos é parado, em Lua, JS, TypeScript, C e Rust
- Só no computador: Windows, Mac e Linux

### Executável `ticotico` (26/12)

- `ticotico.exe` no Windows e `ticotico` no Linux e no macOS; `ticotico.3dsx` e `ticotico.nro` nos consoles. Um atalho ou script que chama `tic80` precisa trocar
- O pacote `.deb`, o menu do Linux e o `.app` do macOS têm nome, ícone e página próprios, e cabem no mesmo computador que um TIC-80 instalado. Um `.tico` abre no Ticotico, e um `.tic` pode abrir nos dois
- Os arquivos da Build se chamam `ticotico-windows`, `ticotico-linux` e assim por diante, e os comandos dos modelos de `templates/` chamam `ticotico`
- Continuam `tic80`: o player da web (`tic80.js` e `tic80.wasm`, que as páginas procuram por esse nome), o alvo do CMake e o Android, que muda junto com o id e a chave

### Fork em dia (20/12)

- Código antigo (Lua 5.4) guardado em `antigo/lua54`; `main` trazido para o commit atual do oficial (1.5-dev)
- Um clone limpo compila e passa nos 48 testes do oficial
- Repositório renomeado para `TIC-80`; com o nome igual ao do oficial, o CI de 3DS e Switch passou
- O Android do fork falha no CI do oficial por não ter as senhas de assinatura; no `fork` passou a usar uma chave descartável por build e o id `com.nesbox.tic.fork`

### Linguagem perdida ao salvar (`fix/lang-chunk`)

O cart pode guardar a linguagem num chunk próprio, e o oficial perde esse chunk ao salvar.

- Correção em `src/cart.c` e teste novo em `tests/cart.c`
- Testes, `clang-format` e `clang-tidy` passam

### Lua 5.5

- Lua 5.5.1 ao lado do 5.3, escolhido pela linha `-- lua: 5.5`; sem a linha, o cart roda no 5.3 como no oficial; versão que a build não tem dá erro no console
- Lua e binding num arquivo só (`onelua.c`), com símbolos `static` para não bater com o 5.3
- `src/api/lua55.c`, `cmake/lua55.cmake`, registro em `src/script.c`
- Demo, bunnymark e teste de conformidade (133 de 133)
- Help: a linha `lua:`
- `new lua` cria cart com `-- lua: 5.5`
- Os antigos `feat/lua55` e `feat/typescript` já estão dentro do `fork`. Para abrir PR deles um dia, dá para recriar a partir de `bee38e1` (Lua 5.5, citar a [#1126](https://github.com/nesbox/TIC-80/issues/1126)) e `229ee47` (TypeScript)

### TypeScript

- `// script: ts`: o [Sucrase](https://github.com/alangpierce/sucrase) 3.35.1 (201 KB, em `vendor/sucrase/`, com `build.sh` para refazer) tira os tipos no início do cart (uns 13 ms) e o código roda no QuickJS do `js`; cada linha fica no lugar, então o erro aponta a linha certa
- `src/api/ts.c` compila o `js.c` de novo com o nome `ts`; `cmake/ts2js.cmake`
- `templates/typescript/tic80.d.ts` e `tsconfig.json`; o `ts-test` confere que toda função de `TIC_API_LIST` está declarada
- Demo, bunnymark, `new ts` e teste de conformidade (133 de 133)
- Uma build só com `ts`, sem `js`, também funciona; no 3DS o `ts` fica desligado, junto com o `js`
- Help: a linguagem `ts`

### Vários scripts num cart: motor

- Arquivos separados por linhas `-- @@@ file: nome.ext`; um arquivo de outra linguagem roda numa VM só dele, aberta no primeiro `require`, e todas dividem a mesma RAM
- `require "nome"`: módulo normal na mesma linguagem, ponte entre linguagens diferentes (passam número, booleano e texto)
- Lua 5.3, Lua 5.5 e JS chamam e são chamados; WASM, Fennel, MoonScript e YueScript só são chamados
- Erro com a linha certa do cart, em qualquer arquivo (Lua e JS)
- O `export` junta tudo num script só quando dá (só Lua 5.3 ou só JS), e aí o cart que vai dentro do jogo roda também no TIC-80
- `help files`

### Lançamentos

- Todo push no `master` roda a Build em todas as plataformas e os testes das features no Linux x64 e arm64, no Windows e no macOS
- Com feature nova (commit `feat...` ou merge de `feat/...`), a Build publica um pre-release `ticotico-<data>-<commit>` com os players **sem o PRO**: Windows, Linux, Linux arm64, macOS Intel e Apple, web e Android. Os com PRO, de Windows, Linux e macOS, ficam um dia nos artefatos da Build. Na pasta *TIC-80 fork PRO* do Drive só estão os de Linux x64 de `2026.12.21-feb2e25` e `2026.12.22-e1c498b`
- Workflow **Pre-release** para publicar à mão
- Os players de Linux e de macOS saem do zip prontos para abrir. Até o `fork-2026.12.25-8f0a4a7`, era preciso dar a permissão com `chmod +x tic80`
- Todo push no `master` também roda o workflow **Checks** do oficial: formatação, `clang-tidy` e os testes todos
- O pre-release não espera o `sdl-macos` nem o runner arm64 do GitHub, que no TIC-80 ficavam sem máquina muitas vezes (nas duas primeiras Builds do Ticotico, os dois rodaram); o jogador de Mac arm64 sai de uma build cruzada no runner Intel e é publicado sem teste num Mac de Apple Silicon
- Publicados como `ticotico-...`:
  - [`2026.12.26-52c03b3`](https://github.com/pessoa736/ticotico/releases/tag/ticotico-2026.12.26-52c03b3): a abertura, o mascote e o nome novos, os tiles da tela de git nas cores do cart e o conserto do `PUT` e do `DELETE` no Android. Jogadores baixados e abertos: no de Linux e no de Windows (pelo Wine), o login por código, clone, commit e PUSH num GitHub de mentira; o da web, num celular simulado. No do Android, só foi conferido que o conserto está dentro
  - [`2026.12.26-74a0c9e`](https://github.com/pessoa736/ticotico/releases/tag/ticotico-2026.12.26-74a0c9e): o login do GitHub por código e a paleta TICOTICO. Os mesmos três jogadores foram abertos
  - [`2026.12.25-1799069`](https://github.com/pessoa736/ticotico/releases/tag/ticotico-2026.12.25-1799069): branches na tela de git, e o branch que o site abre no lugar de sempre `main`. Jogadores baixados e abertos: no de Linux e no de Windows (pelo Wine), um cart enviado pela versão anterior passa para a `master` no primeiro PULL, e criar, trocar, enviar com token e apagar um branch funcionam; o da web abre e responde ao toque num celular simulado
  - [`2026.12.25-29afe3b`](https://github.com/pessoa736/ticotico/releases/tag/ticotico-2026.12.25-29afe3b): a tela de git, o LuaLS e os consertos do token no Windows e do toque no celular. Os mesmos três jogadores foram abertos
  - [`2026.12.25-070f28c`](https://github.com/pessoa736/ticotico/releases/tag/ticotico-2026.12.25-070f28c): o primeiro, sem esses dois consertos
- Publicados ainda como `fork-...`: `2026.12.21-520ff7d`, `-c0ad697` e `-feb2e25`, `2026.12.22-e1c498b`, e `2026.12.25-24f9a4c`, `-90ca9fd`, `-12a032e` e `-8f0a4a7`

### Projeto num repo git

O cart fica ligado a um repo seu, em qualquer servidor `https`, por uma linha no cabeçalho: `-- repo: https://github.com/voce/jogo`. As telas estão no [plano](plan.md#a-tela-de-git).

- Tela de git, a última aba do editor (ALT+7), nas builds para PC e Android:
  - **CHANGES:** o que mudou desde o último commit, por parte do cart, com os tiles desenhados; a mensagem e os botões PULL, COMMIT e PUSH
  - **HISTORY:** os commits, com autor e idade, e OPEN THIS VERSION para abrir uma versão antiga
  - **BRANCHES:** os branches deste aparelho e do servidor, com quantos commits cada um traria. SWITCH troca o cart pelo do branch escolhido, MERGE junta os commits dele no que está em uso, NEW cria um a partir do último commit (ou da versão antiga que está aberta) e DELETE apaga, primeiro daqui e, na segunda vez, do servidor
  - **CONFLICTS:** o que mudou dos dois lados num PULL ou num MERGE (tile, fileira do mapa, som, linhas de código), lado a lado, para escolher com KEEP e fechar com FINISH MERGE
- O branch em uso começa sendo o que o site abre, `main`, `master` ou outro: o servidor diz qual é em cada PULL e PUSH, e o daqui passa a ter esse nome. Até o `ticotico-2026.12.25-29afe3b` era sempre `main`, e num repo que abre na `master` o cart ficava num branch que a página não mostrava
- SWITCH pergunta antes de trocar um cart com mudança sem commit, e DELETE diz quantos commits não estão em nenhum outro branch
- PULL e PUSH rodam numa thread, então o editor não espera a rede. COMMIT, PULL e FINISH MERGE também salvam o arquivo do cart, quando ele tem nome, para o arquivo nunca ficar atrás do repo
- O endereço é pedido na tela, que escreve a linha `repo:`. O nome e o e-mail do autor são perguntados no primeiro commit
- **Login do GitHub com um código**, sem criar token: quando o servidor pergunta quem é, a tela mostra um código, e COPY AND OPEN copia e abre a página do GitHub onde ele é digitado, neste aparelho ou em outro. Quando você autoriza lá, o clone, o PULL ou o PUSH que esperava continua sozinho. O código vale 15 minutos, e a tela aguenta a rede cair e o celular deixar o editor parado atrás do navegador
- Ele pede para escrever só em repos públicos, ou também nos privados quando o do cart é privado. LOGIN, ao lado de PUSH, troca o login ou sai (SIGN OUT). Se o login não enxerga o repo, essa caixa abre sozinha. A permissão é retirada no GitHub, em *Settings > Applications*
- Login por token colado (botão TOKEN), para os outros servidores e para quem quer limitar o acesso a um repo só. Dos dois jeitos, o token só vai para o servidor dele, nunca entra no cart e fica em `.local/git.txt`, na pasta do app, que só o dono do arquivo lê. Endereço com senha dentro é recusado, e o `.gitconfig` da máquina não é lido
- No console: `git clone <endereço>`, `git commit <mensagem>`, `git pull`, `git push`, `git branch <nome>`, `git switch <nome>` e `git merge <nome>`
- Conferido no programa inteiro contra um servidor `https` de teste, com dois "aparelhos" no mesmo PC: clone, commit, push, PULL que juntou o código de um com os tiles do outro, conflito resolvido e token errado ou só de leitura. Também numa janela do tamanho de um celular, só por toque (com o mouse no lugar do dedo) e pelo teclado da tela: ligar ao repo, escrever a mensagem, commit, push com o token colado, um conflito com o PC resolvido no botão KEEP e histórico. Depois, com branches, nos programas de Linux e de Windows e na janela de celular: criar, trocar, juntar, enviar e apagar, aqui e no servidor. Teste novo, `git-screen-test`
- O login com código foi conferido nos mesmos três, com um servidor nesta máquina que responde como a [documentação do GitHub](https://docs.github.com/en/apps/oauth-apps/building-oauth-apps/authorizing-oauth-apps) diz: aprovado, para repo público e privado, recusado, código vencido, *Device Flow* desligado, sem rede, rede que cai e volta, login que o servidor esqueceu e programa fechado no meio. Com o GitHub de verdade, ainda não. Teste novo, `git-login-test`
- `help git`, `help files`, `help hotkeys` e a licença da libgit2 em `help license`

O que há por baixo:

- O cart como árvore de arquivos montada só na memória, sem tocar no disco: um arquivo por script e por parte (`assets/tiles.txt`, `map.txt`...), uma linha por fileira, com linha em branco entre elas e `NNN:` até nas fileiras vazias, para dois aparelhos não darem conflito (`src/studio/cartree.c`)
- Arquivo com marca de conflito é recusado, dizendo qual (o loader da pasta ainda aceita sem avisar e perde os tiles dali para baixo: no teste, sobraram 7 de 181)
- [libgit2](https://github.com/libgit2/libgit2) 1.9.8 em `vendor/` (`BUILD_GIT`, ligado no PC e no Android; GPLv2 com exceção de linkagem, que permite linkar). HTTPS do sistema no Windows e no macOS, mbedTLS 3.6.8 no Linux e no Android
- Clone, pull, commit, push, merge e branches, só com endereço `https://` (`src/studio/git.c`); o pull com conflito não mexe no cart e diz quais arquivos
- Teste com repos locais, sem rede, com o cart só em memória: clone, merge de dois tiles, fast-forward e conflito, nas quatro plataformas de PC

### vVPU

- RAM própria de 64 KB, de `0x18000` a `0x27FFF`, com registradores nos primeiros 64 bytes; `peek`, `poke`, `memcpy` e `memset` chegam até `0x27FFF`; RAM cheia dá erro
- Nos carts WASM, a vVPU fica fora da memória do módulo e é usada pela API
- Núcleo em C: contas com broadcast, `madd`, `lerp`, `wrap`, `clamp`, produto escalar e vetorial, comprimento, distância, normalizar e matriz; recusa formatos que não combinam
- Lua 5.3 e 5.5: `vec(1, 2, 3)`, `vec{{...}}`, `vec.batch(n, dim, ...)`, com operadores. JS e TypeScript: `new Vec(...)`, `Vec.batch(...)`, `data` como `Float32Array`, `Vec<N>` no `tic80.d.ts`. C: `Vec` no `tic80.h`. Rust, desde 29/12: `Batch` no `tic80.rs`
- Comandos pelos registradores (`NEW`, `FREE`, `GET`, `SET`, `RUN`, números em ponto fixo 16.16, registrador `STATUS`) para as linguagens sem a API
- Funções de desenho e de mapa aceitam um vetor no lugar de `x, y`, e um lote desenha em cada vetor: `pix(estrelas, 12)`
- Medido: mover 10 mil pontos em Lua caiu de 0,40 ms para 0,003 ms
- `help ram` e `help vpu`

### Clock de console antigo

Só no fork (o oficial [recusou limite de CPU](https://github.com/nesbox/TIC-80/issues/1788)). Vale para carts com `-- clock: 3.58`.

- vCPU de 3,58 MHz (Super Nintendo): uma instrução da VM é um ciclo, 59.667 por quadro. vVPU de 10,7 MHz (Super FX): cada conta num componente é um ciclo, 178.333 por quadro
- Contador do Lua 5.3 e 5.5 (um gancho a cada 128 instruções, cobre Fennel, MoonScript e YueScript) e do JS e TypeScript (pela interrupção do QuickJS). Medido: um laço de 30 mil voltas pula 10 quadros a 0,358 MHz nos três
- Passou do limite, o quadro seguinte é pulado; nada trava nem dá erro. Carregar e o `BOOT` não contam
- C, Rust e WASM, desde 29/12: ao rodar, uma cópia do módulo ganha um contador, e o módulo do cart não muda. Uma instrução é um ciclo, e as que só nomeiam um valor são de graça. O mesmo quadro pesado pula 13 quadros em Lua, 12 em C e 10 em Rust. Contas como `sinf`, que em C são feitas passo a passo, gastam mais
- Com o contador, o servidor MCP para um laço sem fim em C e Rust
- `new` cria cart com `clock: 3.58`; linguagem sem contador ignora a linha com um aviso
- `help spec`

### Vários scripts num cart: interface

O cart é um cartão de memória: o código (64 KB, 512 KB no PRO) guarda todos os arquivos, em blocos de 1 KB.

- Tela do cartão (ícone na barra, ALT+6): grade de blocos, uma cor por arquivo, lista com nome e blocos. INS cria código, SHIFT+INS cria dados (`.txt`, `.json`, `.csv`), F2 renomeia, CTRL+D copia, DEL apaga com confirmação, ENTER abre
- Arquivos de dados ficam no cart e não rodam; `require` de um deles dá erro e o export recusa juntar
- O editor de código mostra um arquivo por vez, sem as linhas `@@@`; CTRL+PGUP e CTRL+PGDN passam de arquivo; o erro abre o arquivo na linha certa; ALL FILES no menu mostra o código inteiro
- `help files`

### `io` e `os` só do fantasy computer

- `io.open` e `io.lines` só leem os arquivos do próprio cart, pelo nome com extensão (`read`, `lines`, `seek`, `close`; `write` dá erro). `os.time`, `os.clock`, `os.date` e `os.difftime`. Lua 5.3 e 5.5
- Fora: `os.execute`, `os.exit`, `os.remove`, `os.rename`, `os.getenv`, `os.tmpname`, `os.setlocale`, `io.open` fora do cart, `io.popen`, `io.write`, `io.input`
- JS e TypeScript: `readFile("levels.txt")` dá o texto ou `undefined`
- `require` não procura mais `.lua` no disco (no oficial, um cart muda `package.path` e roda qualquer `.lua` da máquina; testado); só `package.preload` e os arquivos do cart; `package.loadlib` saiu. Fica só no fork

### C

- Escolhido o caminho compilado pelo `clang` do PC para WASM (21/12); a comparação com a PicoC está no [plano](plan.md#c-interpretado-ou-compilado)
- `// script: c`, arquivos `.c` e `.h` no cart, cor de sintaxe, outline das funções e `new c` com demo
- Ao rodar, compila só se a fonte mudou (o módulo leva o hash da fonte numa seção do WASM); sem `clang`, roda o módulo que veio no cart; compila sem travar a tela
- `clang --target=wasm32` chamado sem shell, numa pasta temporária, com a saída no console; erro com a linha do cart (`cart:12:5: error: ...`) e o editor vai até ela (`src/studio/ccompile.c`)
- Nada da máquina: `#include` só aceita `tic80.h`, os `.h` do cart e cabeçalhos tipo `stdint.h`; `#embed`, `__has_include`, `_Pragma` e `#pragma GCC dependency` dão erro, mesmo escondidos
- `tic80.h` com a API e um pouco de biblioteca C (`memcpy`, `memset`, `strlen`, `itoa10`, `sinf`, `cosf`, `atan2f`, `sqrtf`...)
- Um `.c` num cart Lua é chamado com `require`; o `export` compila antes e entrega `wasm`, que o oficial roda
- `help files`

### Sugestões e tipos no editor

- Caixa de sugestões sob o cursor, para todas as linguagens: nomes do cart (também dos outros arquivos), palavras da linguagem e a API com os parâmetros. Abre depois de duas letras ou de um ponto, ou com Ctrl+Space; setas escolhem, Tab ou Enter aceitam (Enter quebra a linha se a palavra já é um nome), Esc fecha, o mouse também escolhe. `EDITOR > SUGGEST` liga e desliga
- Cor nova do tema, `TYPE`, o ciano claro (11) quando o tema não a define: tipos embutidos e declarados em TypeScript (`class`, `interface`, `type`, `enum`), em C (`struct`, `enum`, `typedef`) e as anotações dos comentários, como o LuaLS (`---@class`, `---@param`...) e o JSDoc (`{number}`) as leem
- Desempenho: o índice é refeito no máximo a cada 10 ticks e só se o texto mudou (uns 2 ms num cart de 64 KB); a cor dos tipos custa menos de 1,5 ms a mais por edição num cart de 64 KB
- `help hotkeys` e `help files` falam da caixa e da cor; os testes `code-text-test` e `code-suggest-test` entram no CI
- Checagem de tipos do TypeScript (`src/studio/typecheck.c`): depois de uma pausa na digitação, o editor manda os arquivos do cart para o compilador do TypeScript, que roda num QuickJS próprio, numa thread própria, e guarda o último programa para conferir só a edição. Linha com problema ganha uma barra na margem, e a mensagem aparece embaixo com o cursor nela. `EDITOR > CHECK` liga e desliga; no Android nasce desligada. O `typescript.js` (9 MB) não vem no programa: fica numa pasta `typescript/` do TIC-80, com os `lib.*.d.ts` ao lado, ou onde `TIC80_TYPESCRIPT` apontar. No PC, 1,8 s a primeira checagem de um cart de 64 KB. `typecheck-test` e o teste do editor rodam no CI com o `typescript` do npm
- A checagem conhece os tipos da API do TIC-80 (`print`, `spr`, `btn`, `mouse`, `pix`... o resto entra como `any`) e lê o nível dos alertas de um comentário nas dez primeiras linhas: `// check: unused=warn, implicit-any=off, strict=off` (também com `--`). O problema também é sublinhado no texto, na palavra onde começa
- Checagem do Lua pelo [LuaLS](https://github.com/LuaLS/lua-language-server), quando ele está instalado (`src/studio/lsp.c`): o editor abre o programa, passa os arquivos do cart como documentos em memória e mostra os problemas do mesmo jeito, com a barra, a mensagem e o sublinhado. Ele é procurado em `luals/bin/`, na pasta do TIC-80, no `TIC80_LUALS` e no PATH; `-- check: unused=warn` mostra os nomes sem uso. Testado com um servidor de mentira que fala o mesmo protocolo, ainda não com o LuaLS de verdade
- O LuaLS recebe do editor as configurações do cart: a versão do Lua (5.3 ou 5.5), as funções e os callbacks do TIC-80 (`cls`, `spr`, `TIC`, `vec`...) como nomes conhecidos, e a telemetria desligada. A versão `fork-2026.12.25-8f0a4a7` não fazia isso, e ele marcaria cada `cls` como nome desconhecido
- A mensagem do problema aparece inteira, em até três linhas sobre a barra de status: vermelha para erro, laranja para aviso. Se o LuaLS não abre ou para, o editor diz isso ali por alguns segundos. Os avisos seguem a aba aberta e continuam lá quando o mesmo cart é carregado de novo

### Consertos (25 e 26/12)

Achados abrindo o programa numa janela, com teclado e mouse, e rodando os testes com os analisadores do compilador (AddressSanitizer, UndefinedBehaviorSanitizer e ThreadSanitizer):

- No Linux, ALT com número dentro do editor de código escrevia o número em vez de trocar de aba, e ALT+C não abria o mapa de caracteres. As telas do cartão (ALT+6) e do git (ALT+7) não têm outra tecla
- No Windows, clone, PUSH e PULL sem token, ou com um token errado, mostravam "status code: 401" em vez de abrir a caixa do token. A versão `2026.12.25-070f28c` ainda tem esse erro (o botão TOKEN contorna). O `git-test` ganhou um servidor próprio que pede login a quem chega, para isso falhar no CI
- Um PULL de um repo que só tinha README ou licença trocava um cart ainda sem commit por um vazio, e salvava. Agora o cart fica. A versão `2026.12.25-29afe3b` ainda tem esse erro e os dois seguintes
- `git pull` e `git push` completados com TAB não faziam nada, por causa do espaço que o TAB deixa no fim
- A pergunta antes de um PULL sobre um cart sem commit tinha uma linha a mais do que cabe, e perdia o título. Ela também aparecia de novo depois do login; na versão `2026.12.25-1799069`, ainda aparece
- Fechar o programa com uma resposta da rede a caminho usava memória já devolvida. O teste da rede no PC, `net-naett-test`, agora roda no CI
- No celular, o teclado da tela some depois de 10 segundos sem toque, e o toque que o traz de volta dava errado: a imagem subia debaixo do dedo. O botão tocado se perdia, e no editor de código o toque virava um arrasto que selecionava um pedaço do texto, pronto para ser apagado pela próxima letra. Se o toque era embaixo, saíam escritas as letras que passavam pelo dedo. Agora o teclado espera o dedo levantar, em todos os editores. Teste novo, `controls-test`
- Na tela de git, os tiles aparecem com as cores do cart. Antes iam para a cor mais parecida do estúdio, e com a paleta nova as 16 cores da antiga viravam 10: em CONFLICTS, onde se escolhe pelo desenho, uma camisa azul e uma verde ficavam iguais. Só a versão `2026.12.26-74a0c9e` tem esse erro
- No Android, salvar um cart na estante do SURF, apagar um de lá e curtir saíam como outro tipo de pedido (`POST` no lugar de `PUT` e `DELETE`), porque a biblioteca de rede abre a conexão antes de dizer o que quer. A build do Android agora usa uma cópia corrigida dela (`patches/naett-android-method.patch`). O erro vem do oficial. Conferido no PC, com o código de rede do Android sobre a mesma biblioteca que o Android usa; o login do GitHub por código passou no mesmo teste
- A caixa de sugestões lia os nomes dos arquivos do cart depois de eles saírem da memória
- A cor do código lia até três letras além do fim do texto, com o cart cheio
- Fechar um cart no player não devolvia a RAM dele
- O último botão do quarto controle usava uma conta sem resultado definido em C

Menos os do git e o da caixa de sugestões, eles vêm do oficial e estão na lista de [correções para sugerir](ROADMAP.md#2-correções-para-o-oficial).

### Help

- `help ram` (RAM da vVPU), `help files`, `help vpu`, `help spec` (clock), `help git` e as teclas novas em `help hotkeys`

## Decisões tomadas

| Decisão | Resposta |
| --- | --- |
| Clocks de 3,58 MHz para a CPU e 10,7 MHz para a vVPU? | Sim (21/12), os números do Super Nintendo e do Super FX |
| Registrar um app OAuth no GitHub? | Sim (21/12), na sua conta. Registrado em 25/12, e o *Client ID*, que é público, está no programa. O app precisa de **Enable Device Flow** marcado |
| A correção do `require` que não lê o disco vai para o oficial? | Não (21/12): fica só no fork |
| As features vão para o oficial? | Não (25/12): são para uso próprio. Ao oficial só vão correções, pelo pessoa736/TIC-80 |
| Nome e repositório próprios? | Sim (25/12): Ticotico, uma distribuição baseada no TIC-80, em pessoa736/ticotico |
| Repositório público ou privado? | Público (25/12, já trocado), para os builds do GitHub continuarem de graça |
| C: interpretado ou compilado? | Compilado pelo `clang` do PC (21/12): 2 a 4 vezes mais rápido que o Lua, contra uns 35 vezes mais lento na PicoC |
