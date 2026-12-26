# Roadmap do Ticotico

O que **falta** fazer no Ticotico, uma distribuição baseada no [TIC-80](https://github.com/nesbox/TIC-80). O que já está pronto fica no [CHANGELOG.md](CHANGELOG.md); os motivos e as medidas de cada escolha, no [plano](plan.md). Ao terminar uma tarefa, ela sai daqui e entra no changelog.

Revisado em 26 de dezembro de 2026, conferindo no código do `master` (`74a0c9ee`) o que ainda falta. A base do oficial é o commit `3f80fb39` (1.5-dev), que ainda é o mais novo de lá. As etapas estão na ordem de fazer; os números são os de sempre, para os links continuarem valendo.

## Ordem

| | Etapa | O que falta | Segura em |
| --- | --- | --- | --- |
| 1 | [15. Nome e identidade](#15-nome-e-identidade) | Mascote, cart de início, abertura, nome e pasta própria (a paleta está pronta) | Você escolher o mascote; o nome não espera |
| 2 | [17. Qualidade de vida](#17-qualidade-de-vida), as pequenas | CTRL+H, ir para a definição, RECENT, medidor do clock | Nada |
| 3 | [16. README e wiki](#16-readme-e-wiki) | Tudo | O nome, para as imagens; a wiki, a primeira página |
| 4 | [18. Servidor MCP](#18-servidor-mcp) | Tudo | Nada |
| 5 | [17. Qualidade de vida](#17-qualidade-de-vida), o resto | Cópia de segurança, exportar com o jogador próprio | Nada |
| 6 | [7. Rust](#7-rust), com [8](#8-vvpu) e [9](#9-clock-de-console-antigo) | Tudo menos o protótipo; a vVPU nele; contador de ciclos em C e Rust | Nada, desde 26/12 |
| 7 | [10b. Editor](#10b-sugestões-tipos-e-checagem-no-editor) | Medir no celular, índice em segundo plano, mais alertas | Um celular, só para medir |
| 8 | [6. Git](#6-projeto-num-repo-git) | A pasta opcional | Nada |
| 9 | [12. Rhai](#12-rhai) | Tudo menos o protótipo | Nada depende dele |
| 10 | [13. Help](#13-help) | Revisão de `spec` e `api` | Fica por último |
| | [2. Correções para o oficial](#2-correções-para-o-oficial) | Um PR para abrir e oito para sugerir | À parte, quando você quiser |

Prontas: 1 (fork em dia), 3 (Lua 5.5), 4 (TypeScript), 5 e 10 (vários scripts num cart), 11 (`io` e `os`), 14 (C), a tela de git com branches e login (a parte principal da 6), a vVPU em Lua, JS, TypeScript e C (8), e o clock em Lua, JS e TypeScript (9).

**Esperando você:**

- Escolher o mascote (etapa 15)
- Criar a primeira página da [wiki](https://github.com/pessoa736/ticotico/wiki) (etapa 16)
- Conferir se **Enable Device Flow** está marcado no [app do GitHub](https://github.com/settings/developers), e entrar uma vez pela tela de git (etapa 6)
- [Abrir o PR](https://github.com/nesbox/TIC-80/compare/main...pessoa736:fix/lang-chunk?expand=1) da linguagem perdida (etapa 2)

## Etapas

### 15. Nome e identidade

Quem abre o programa vê Ticotico, com cara própria, e lê que ele vem do TIC-80. O desenho das telas e o motivo de cada escolha estão no [plano](plan.md#identidade). A paleta TICOTICO, a primeira parte, já está no `master`.

O que não muda, para os carts abrirem igual nos dois: o formato `.tic`, a função `TIC()`, os nomes `tic80.h`, `tic80.d.ts` e `tic80.rs`, as variáveis `TIC80_*`, e os créditos e as licenças do original.

**Visual**

- [ ] Mascote: escolher entre os dois esboços ([figura](img/identidade.png))
- [ ] Cart de início: o mascote do TIC-80 sai dos 18 carts de `new` (17 em `demos/` e o de C, que só existe pronto em `build/assets/`) e dos 5 de `templates/`. O código do "HELLO WORLD!" fica o mesmo
- [ ] Abertura: o nome grande, as quatro listras, a versão e `based on TIC-80`. As mesmas linhas no topo do console. `--skip` continua pulando
- [ ] Ícones a partir do mesmo desenho: Windows, macOS, Linux, web, Android, 3DS, Switch, e a moldura do cart `.png` (`build/cart.png`)

**Nome**

- [ ] Janela, menu, `QUIT`, textos do `help` e linha de comando: quase tudo sai de `TIC_NAME` (`src/studio/system.h`) e de umas 20 frases soltas
- [ ] Versão própria, a data do lançamento, com a do TIC-80 de base ao lado. Hoje aparece só `1.5.52-dev`, que é do TIC-80
- [ ] Pasta própria. Hoje o Ticotico usa a mesma do TIC-80 (`com.nesbox.tic/TIC-80`), então os dois no mesmo PC dividem carts e configuração. Na primeira abertura, ele copia a pasta antiga e não apaga nada
- [ ] Executável `ticotico`, com o nome novo nos pacotes, na Build e nos atalhos do Linux
- [ ] Android: id e nome próprios, e uma chave fixa de assinatura, **os três na mesma versão**. Hoje cada Build usa uma chave descartável, e atualizar pede desinstalar, o que apaga os carts do celular. O id novo instala ao lado do antigo, então dá tempo de copiar os carts

**Ligações com o TIC-80 que hoje enganam**

- [ ] O aviso de versão nova pergunta ao site do TIC-80, e anunciaria uma versão que não é a sua. Passa a olhar os lançamentos do Ticotico
- [ ] SURF e o login do site usam o `dev.tic80.com`, o site de testes, porque o Ticotico conta como versão de desenvolvimento. Passam para o `tic80.com`, com o programa se apresentando como Ticotico

**Pronto quando** nenhuma tela diz TIC-80, fora `based on TIC-80`, os créditos e o que é mesmo do site dele; e um cart novo abre igual no oficial.

### 16. README e wiki

Em inglês, como o programa, com uma versão em português do README. Vem depois do nome, para as imagens já saírem certas. O roteiro das páginas está no [plano](plan.md#readme-e-wiki).

- [ ] README do `master`: hoje é o do TIC-80, com os downloads, a loja e a comunidade dele. O novo diz o que é o Ticotico, o que muda, onde baixar, como compilar e os créditos
- [ ] `README.pt-BR.md`
- [ ] Você cria a primeira página da [wiki](https://github.com/pessoa736/ticotico/wiki): enquanto ela não existe, o GitHub não aceita o envio das outras
- [ ] Wiki só com o que é do Ticotico: instalar, arquivos no cart, TypeScript, C, Lua 5.5, vVPU, clock, git, checagem no editor, paleta e compatibilidade. O que é igual aponta para a [wiki do TIC-80](https://github.com/nesbox/TIC-80/wiki)
- [ ] Página de referência gerada por `export help`, para não ficar velha

**Pronto quando** alguém que nunca viu o projeto instala e faz um cart só com o README e a wiki.

### 17. Qualidade de vida

Conferido no código em 26/12: nada disto está à mão hoje. Substituir e ir para a definição já existem, mas só no modo vi.

**Pequenas**

- [ ] Substituir texto com CTRL+H e no menu do editor
- [ ] Ir para a definição do nome sob o cursor, também em outro arquivo do cart
- [ ] RECENT no menu, com os últimos carts, e abrir o último ao iniciar (opção)
- [ ] O console lembra os comandos entre uma vez e outra
- [ ] Medidor na tela do jogo: quanto do clock da CPU e da vVPU o quadro gastou. Hoje um cart com `clock: 3.58` fica lento sem dizer por quê

**Médias**

- [ ] Cópia de segurança: recuperar o que não foi salvo se o programa fechar, e guardar as últimas versões de cada save
- [ ] Prévia de animação no editor de sprites

**Grande**

- [ ] `export` com os jogadores do Ticotico. Hoje html, Windows e Mac baixam o jogador do TIC-80, então um cart com TypeScript, Lua 5.5, vVPU ou vários scripts de linguagens diferentes não roda exportado. A Build já compila jogadores de exportação; falta publicá-los e apontar para eles

**Pronto quando** as pequenas estão no `help hotkeys` e um cart em TypeScript exportado para html roda no navegador.

### 18. Servidor MCP

O Claude, ou outro assistente que fale [MCP](https://modelcontextprotocol.io), abre um cart, muda, roda e vê a tela. Fica dentro do próprio programa, em `ticotico --mcp`, sem janela e sem instalar mais nada. As ferramentas e os cuidados estão no [plano](plan.md#servidor-mcp).

- [ ] Rodar e ver: abrir um cart, rodar alguns quadros com botões apertados e devolver a imagem, o `trace` e o erro com a linha
- [ ] Editar: arquivos do cart, tiles, mapa, paleta e sons
- [ ] Conferir: a checagem do editor e a API do `help` como consulta
- [ ] Limites: só os carts da pasta escolhida, nada de `git push`, e uma cópia antes de cada save. A cópia nasce aqui, e a etapa 17 a leva para o editor
- [ ] Teste no CI, e a página na wiki

**Pronto quando** o Claude faz um jogo pequeno do zero, vendo a tela, e o editor aberto ao lado mostra cada save (ele já recarrega o cart quando o arquivo muda).

### 7. Rust

A fonte fica no cart, o `rustc` do PC compila para WASM, e o resultado vai no chunk binário que o TIC-80 já tem. O C (etapa 14, pronta) já fez a parte comum: o hash da fonte no módulo, o compilador chamado sem shell numa pasta temporária, a saída e a linha do erro no console, o `export` como `wasm` (`src/studio/ccompile.c`). O Rust entra pelo mesmo caminho. Só o protótipo rodou. Nada mais segura esta etapa: em 26/12, o alvo `wasm32-unknown-unknown` instalou na máquina de trabalho e o `rustc` 1.100.1 compilou um `TIC()` de teste.

- [ ] Ctrl+R compila só se a fonte mudou, comparando o hash
- [ ] Chamar o `rustc` sem shell e sem travar a tela, com a saída no console
- [ ] `tic80.rs` com a API, sem cargo
- [ ] Sem LTO no Ctrl+R (0,16 s) e com LTO no export (até 1 s)
- [ ] Cart baixado roda o WASM que veio junto e nunca compila sozinho. Projeto clonado pergunta antes de compilar
- [ ] Help: `script: rust`

**Pronto quando** o erro do `rustc` aparece no console, com a linha do cart.

### 8. vVPU

Pronta em Lua, JS, TypeScript e C.

- [ ] Rust: a mesma API no `tic80.rs` (com a etapa 7)

**Pronto quando** o mesmo exemplo de partículas roda em Lua, JS, TypeScript e Rust.

### 9. Clock de console antigo

Pronto em Lua, JS e TypeScript, e na vVPU.

- [ ] Rhai (contador de operações), quando ele chegar
- [ ] Rust e C: um contador posto no WASM ao compilar

**Pronto quando** um cart com a linha fica lento no mesmo ponto em Lua e em TypeScript (já é verdade) e nas linguagens de WASM.

### 10b. Sugestões, tipos e checagem no editor

A caixa de sugestões, a cor dos tipos, a checagem do TypeScript e a do Lua pelo LuaLS já estão prontas (veja o [CHANGELOG](CHANGELOG.md#sugestões-e-tipos-no-editor)). **Desempenho vem primeiro**: nada disso pode travar a digitação nem o Ctrl+R.

- [ ] Conferir com o LuaLS de verdade: os testes usam um servidor de mentira, que fala o mesmo protocolo
- [ ] Índice da caixa refeito numa thread em segundo plano (hoje é refeito na própria thread, no máximo a cada 10 ticks e só se o texto mudou: uns 2 ms num cart de 64 KB)
- [ ] Medir no celular: quanto tempo leva a checagem de um cart de 64 KB e quanta memória ela usa. No PC já medido (25/12), com o QuickJS do programa e o TypeScript 5.9 em `strict`: carregar o `typescript.js` (9 MB) leva 0,4 s, a primeira checagem 1,8 s, 79 MB de heap e 116 MB de pico
- [ ] Mais alertas na linha `check:` (hoje só `strict`, `implicit-any` e `unused`) e os tipos que faltam da API (`mouse`, `map`... já estão; o resto é `any`)
- [ ] Decidir se o `typescript.js` passa a vir embutido (hoje é um arquivo que você põe em `typescript/`; trocar é mexer só em `typeckLoadCompiler`)

**Pronto quando** a checagem estiver medida num celular.

### 6. Projeto num repo git

A tela de git está pronta, com PULL, COMMIT, PUSH, histórico, branches e conflitos, e serve qualquer servidor `https`: GitHub, GitLab, Codeberg ou um próprio (veja o [CHANGELOG](CHANGELOG.md#projeto-num-repo-git) e as telas no [plano](plan.md#a-tela-de-git)). No GitHub, o login é com um código digitado no site; nos outros servidores, com um token colado.

Conferir fora do computador de teste:

- [ ] O login com código no GitHub de verdade. Até aqui, só com um servidor que o imita. Se a tela disser "Device Flow is off", é a opção **Enable Device Flow** da página do app
- [ ] Um PC e um celular de verdade no mesmo repo do GitHub, trocando de branch e juntando. O PUSH com token para o GitHub já funcionou num uso real (25/12); o resto foi com dois "aparelhos" no mesmo PC e uma janela do tamanho de um celular, num servidor `https` de teste

Se fizer falta:

- [ ] Login com código no GitLab (17.3 ou mais novo). Pede outro app, registrado lá, e o token de lá vence em 2 horas, então o programa precisa renová-lo ([documentação](https://docs.gitlab.com/api/oauth2/)). Por enquanto, o GitLab entra com um token colado

A pasta (opcional). **Por padrão, tudo continua dentro do `.tic`.** Quem quiser abrir os arquivos em outro editor pede uma pasta de verdade:

```text
meu-jogo/        só com "project meu-jogo"
  main.lua       cabeçalho, com "-- repo: <url>", e código principal
  inimigo.lua    um arquivo por script
  assets/
    tiles.txt    um tile por linha
    map.txt      uma fileira do mapa por linha
```

- [ ] `project <nome>` abre o cart como pasta, portado de `antigo/lua54` sem as pastas do LuaRocks; `save` e `load` de pasta usam as seções de texto de `src/studio/project.c` (pedem `-DBUILD_PRO=On`)
- [ ] Na pasta: `.gitattributes` com `eol=lf` e `.gitignore` com `*.wasm`
- [ ] O mesmo teste de git com a pasta, quando ela existir

Na web, no 3DS, no Switch e no Raspberry Pi sem sistema não há git: a libgit2 não roda no navegador, e os outros não têm rede ou arquivos do jeito que ela precisa.

**Pronto quando** um PC e um celular mudam partes diferentes do mesmo jogo e o PULL junta tudo.

### 12. Rhai

Por último, porque nada depende dele. Custa 2,2 MB, exige cargo na build e é de 5 a 13 vezes mais lento que o Lua nos testes. Só o protótipo rodou.

- [ ] Crate em `src/api/rhai/` e ponte em `src/api/rhai.c`
- [ ] Desligado por padrão; liga com `-DBUILD_WITH_RHAI=ON`
- [ ] Linux, Windows e macOS primeiro
- [ ] Contador de operações ligado ao clock
- [ ] Help: a linguagem `rhai`, e a licença dele

**Pronto quando** a demo de partículas roda em Rhai dentro do clock de 3,58 MHz.

### 13. Help

Cada etapa atualiza o `help` da sua parte. Já estão `ram`, `files`, `vpu`, o clock em `spec`, os comandos e a tecla do git e a licença da libgit2. No fim, uma revisão confere tudo junto:

- [ ] `help spec`: revisar com as linguagens novas, a vVPU e os clocks
- [ ] `help api`: revisar as funções da vVPU

**Pronto quando** tudo o que o Ticotico acrescenta aparece no `help`.

### 2. Correções para o oficial

O pessoa736/TIC-80 serve só para isto: cada correção vira um branch `fix/...` e um PR pequeno. O Ticotico já tem todas.

- [ ] A linguagem do cart se perde ao salvar. Correção e teste prontos no `fix/lang-chunk`, e passam no `clang-format` e no `clang-tidy`: [abrir o PR](https://github.com/nesbox/TIC-80/compare/main...pessoa736:fix/lang-chunk?expand=1)

Achadas no caminho e ainda sem branch lá. São de poucas linhas:

- [ ] No Linux, ALT com número dentro do editor de código escreve o número em vez de trocar de aba (`src/system/sokol/main.c`)
- [ ] No celular, o toque que traz de volta o teclado da tela vira um arrasto, que perde o botão tocado ou seleciona um pedaço do código (`src/system/sokol/controls.c`)
- [ ] A cor do código lê até três letras além do fim do texto, com o cart cheio (`memcmp` em `src/studio/editors/code/text.c`)
- [ ] `tic_core_close` não devolve a RAM do cart, 96 KB a cada vez que um player fecha um cart (`src/core/core.c`)
- [ ] O último botão do quarto controle usa uma conta sem resultado definido em C (`1 << 31` em `src/core/io.c`)
- [ ] 3DS e Switch só compilam num repositório chamado `TIC-80` (caminho fixo em `cmake/gravity.cmake`)
- [ ] Fechar o programa com uma resposta da rede a caminho usa memória já devolvida (`tic_net_close` em `src/studio/net.c`)
- [ ] No Android, `PUT` e `DELETE` saem como `POST`: salvar e apagar na estante do SURF, e curtir. O erro é da biblioteca de rede, a [naett](https://github.com/erkkah/naett), na versão que o TIC-80 usa: antes de sugerir, ver se a mais nova já corrigiu. Aqui, a correção é o `patches/naett-android-method.patch`

## Repositórios e branches

- **[pessoa736/ticotico](https://github.com/pessoa736/ticotico)**, este aqui:
  - **`master`**: tudo o que o Ticotico acrescenta ao TIC-80, num branch só.
  - **`doc`**: os documentos, que não trocam PR com ninguém (ver o [README](README.md)).
- **[pessoa736/TIC-80](https://github.com/pessoa736/TIC-80)**, só para sugerir correções ao oficial:
  - **`main`**: igual ao oficial, para comparar e para começar uma correção.
  - **`fix/...`**: uma correção, saindo do `main` **do oficial** e levando só ela. Hoje há o `fix/lang-chunk`.
  - O `fork` e o `doc` de lá pararam em 25 de dezembro e não recebem mais nada.

Uma correção para o oficial, no clone do `TIC-80`:

```sh
git remote add oficial https://github.com/nesbox/TIC-80   # só na primeira vez
git fetch oficial
git switch --no-track -c fix/nome oficial/main            # começar a correção
git rebase oficial/main                                   # antes do PR
```

No clone do `ticotico`, o que chega de fora entra por merge no `master`:

```sh
git remote add oficial https://github.com/nesbox/TIC-80   # só na primeira vez
git remote add tic80 https://github.com/pessoa736/TIC-80  # só na primeira vez
git fetch oficial main && git merge FETCH_HEAD            # novidades do oficial
git fetch tic80 fix/nome && git merge FETCH_HEAD          # uma correção que ainda não entrou lá
```

Cada feature atualiza o `help` da sua parte.

## Antes de abrir um PR no oficial

Só correções vão para o oficial. As regras e o que ele já recusou estão no [plano](plan.md#contribuir-com-o-oficial). O CI de lá confere:

- `clang-format` 20.1.6 nos arquivos alterados
- `clang-tidy` 20.1.0
- Nenhum aviso com `-Wall -Wextra -Werror`
- `ctest` passa com `-DBUILD_TESTS=ON`

## Para acrescentar uma linguagem

- `src/api/<lang>.c`, `cmake/<lang>.cmake` e registro em `src/script.c`
- Demo e bunnymark em `demos/`
- Teste em `tests/conformance/probes/`
- Nome nas listas de `build.yml`, `assets.sh`, `package.sh` e `check-export-stubs.sh`
