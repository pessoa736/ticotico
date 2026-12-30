# Roadmap do Ticotico

O que **falta** fazer no Ticotico, uma distribuição baseada no [TIC-80](https://github.com/nesbox/TIC-80). O que já está pronto fica no [CHANGELOG.md](CHANGELOG.md); os motivos e as medidas de cada escolha, no [plano](plan.md). Ao terminar uma tarefa, ela sai daqui e entra no changelog.

Revisado em 29 de dezembro de 2026, conferindo no código do `master` (`f0a5b05`) o que ainda falta. A base do oficial é o commit `3f80fb39` (1.5-dev), que ainda é o mais novo de lá. As etapas estão na ordem de fazer; os números são os de sempre, para os links continuarem valendo.

## Ordem

| | Etapa | O que falta | Segura em |
| --- | --- | --- | --- |
| 1 | [16. README e wiki](#16-readme-e-wiki) | Publicar a wiki, já escrita | A primeira página dela |
| 2 | [18. Servidor MCP](#18-servidor-mcp) | Só uma conversa de verdade com o Claude fazendo um jogo | Um PC com o Claude Code e o Ticotico |
| 3 | [10b. Editor](#10b-sugestões-tipos-e-checagem-no-editor) | Juntar o PR 21, decidir de onde vem o TypeScript, medir no celular | Você, no PR e na decisão; um celular, só para medir |
| 4 | [21. Celular](#21-celular) | Tudo; o plano e o esboço estão prontos | Um celular, para conferir cada parte |
| 5 | [6. Git](#6-projeto-num-repo-git) | A pasta opcional | Nada |
| 6 | [20. Menu do jogo pelo código](#20-menu-do-jogo-pelo-código) | Tudo | Nada |
| 7 | [12. Rhai](#12-rhai) | Tudo menos o protótipo | Nada depende dele |
| 8 | [13. Help](#13-help) | Revisão de `spec` e `api` | As linguagens novas |
| 9 | [19. Wiki dentro do Ticotico](#19-wiki-dentro-do-ticotico) | Tudo | Fica por último: usa os textos da 16 e da 13 |
| | [2. Correções para o oficial](#2-correções-para-o-oficial) | Um PR para abrir e oito para sugerir | À parte, quando você quiser |

Prontas: 1 (fork em dia), 3 (Lua 5.5), 4 (TypeScript), 5 e 10 (vários scripts num cart), 7 (Rust), 8 (vVPU, em Lua, JS, TypeScript, C e Rust), 11 (`io` e `os`), 14 (C), 15 (nome e identidade), a tela de git com branches e login (a parte principal da 6), o clock (9, menos no Rhai, que vem com a 12), a qualidade de vida (17) e o README (16).

**Esperando você:**

- Juntar o [PR 21](https://github.com/pessoa736/ticotico/pull/21), do editor, quando os testes passarem, e escolher de onde vem o TypeScript (etapa 10b)
- Abrir o SURF e fazer um `login` no `tic80.com`, que daqui não dá para testar, e instalar o app novo no celular
- Ligar o servidor MCP no Claude Code e pedir um jogo pequeno: `claude mcp add ticotico -- /caminho/do/ticotico --mcp` (etapa 18)
- Criar a primeira página da [wiki](https://github.com/pessoa736/ticotico/wiki) (etapa 16)
- Conferir se **Enable Device Flow** está marcado no [app do GitHub](https://github.com/settings/developers), e entrar uma vez pela tela de git (etapa 6)
- [Abrir o PR](https://github.com/nesbox/TIC-80/compare/main...pessoa736:fix/lang-chunk?expand=1) da linguagem perdida (etapa 2)

## Etapas

### 16. README e wiki

O README já está pronto (veja o [CHANGELOG](CHANGELOG.md#readme-2612)). A wiki está escrita, em inglês, com 16 páginas: instalar, arquivos no cart, TypeScript, C, Rust, Lua 5.5, vVPU, clock, paleta, git, checagem no editor, prévia de animação, compatibilidade, assistentes de IA e a referência, que sai do `export help`. O que é igual aponta para a [wiki do TIC-80](https://github.com/nesbox/TIC-80/wiki). O roteiro está no [plano](plan.md#readme-e-wiki).

- [ ] Você cria a primeira página da [wiki](https://github.com/pessoa736/ticotico/wiki): enquanto ela não existe, o GitHub não aceita o envio das outras
- [ ] Enviar as 16 páginas

**Pronto quando** alguém que nunca viu o projeto instala e faz um cart só com o README e a wiki.

### 18. Servidor MCP

O Claude, ou outro assistente que fale [MCP](https://modelcontextprotocol.io), abre um cart, muda, roda e vê a tela. O servidor já está pronto (veja o [CHANGELOG](CHANGELOG.md#servidor-mcp-2612)); os motivos estão no [plano](plan.md#servidor-mcp).

- [ ] Uma conversa de verdade: o Claude faz um jogo pequeno pelo servidor, com o editor aberto ao lado

**Pronto quando** o Claude faz um jogo pequeno do zero, vendo a tela, e o editor aberto ao lado mostra cada save (ele já recarrega o cart quando o arquivo muda).

### 10b. Sugestões, tipos e checagem no editor

A caixa de sugestões, a cor dos tipos, a checagem do TypeScript e a do Lua pelo LuaLS já estão prontas (veja o [CHANGELOG](CHANGELOG.md#sugestões-e-tipos-no-editor)). **Desempenho vem primeiro**: nada disso pode travar a digitação nem o Ctrl+R.

Prontos no [PR 21](https://github.com/pessoa736/ticotico/pull/21), que espera ser juntado: a caixa sugere depois do ponto só os campos daquele objeto ([issue 20](https://github.com/pessoa736/ticotico/issues/20)) e as bibliotecas da linguagem, o índice dela sai numa thread nos carts grandes, a checagem conhece a API inteira e tem sete níveis a mais, e o LuaLS de verdade foi testado.

- [ ] Medir no celular: quanto tempo leva a checagem de um cart de 64 KB e quanta memória ela usa. No PC já medido (25/12), com o QuickJS do programa e o TypeScript 5.9 em `strict`: carregar o `typescript.js` (9 MB) leva 0,4 s, a primeira checagem 1,8 s, 79 MB de heap e 116 MB de pico
- [ ] Decidir de onde vem o `typescript.js`: um comando que o baixa do npm (o recomendado), embutido no programa (uns 1,7 MB a mais nele e em cada jogo exportado) ou, como hoje, um arquivo que você põe em `typescript/`

**Pronto quando** a checagem estiver medida num celular.

### 21. Celular

Pedida em 29 de dezembro: usar o app no celular com conforto, sem perder a identidade nem a cara do TIC-80. Os problemas medidos, as regras de desenho e o esboço estão no [plano](plan.md#celular). Cada parte abaixo já serve sozinha, e nenhuma muda o PC nem a tela de 240x136 dos jogos.

![Hoje e a proposta, no código e nos sprites](img/celular.png)

**Parte 1: tirar o que atrapalha.** Mudanças pequenas, sem desenho novo.

- [ ] Teclado da tela só onde se digita: console, código e campos de texto. Hoje ele cobre metade da tela também nos sprites, no mapa e nos sons
- [ ] O botão com o desenho do teclado, no canto de baixo, passa a mostrar e esconder ele: hoje não faz nada. E o teclado não some mais sozinho depois de 10 segundos no meio do código
- [ ] SHIFT, CTRL e ALT que ficam presos com um toque, para não precisar de dois dedos
- [ ] Toque longo no lugar do botão direito, e dois dedos no lugar da roda do mouse: hoje, no toque, essas funções não existem
- [ ] Teclado com o celular deitado, onde hoje não há nenhum
- [ ] O ponteiro do mouse não aparece quando você usa o dedo

**Parte 2: escrever código.**

- [ ] Teclado novo, de 10 colunas, com teclas mais altas, camada de números e símbolos, e uma fileira com o que o código mais usa: `( ) [ ] = " ' , . :`
- [ ] As sugestões do editor viram uma fileira tocável em cima do teclado
- [ ] Arrastar na barra de espaço move o cursor; tocar duas vezes seleciona a palavra, com COPY, CUT e PASTE à vista
- [ ] Segurar uma tecla mostra os símbolos ligados a ela, e uma vibração curta, que dá para desligar

**Parte 3: a tela em pé inteira.**

- [ ] O estúdio desenha numa tela mais alta quando o celular está em pé: a mesma largura de 240 pixels, com a altura que sobrar
- [ ] Barra de cima para o dedo: as abas, o resto do menu e RUN sempre à vista
- [ ] Código, depois sprites, mapa, sons, música, git e o console, um de cada vez. Os que ainda não mudaram seguem como hoje
- [ ] Pinça para aproximar no sprite e no mapa

**Parte 4: abrir e jogar.**

- [ ] Uma tela inicial com os carts em figuras, os recentes primeiro, e NEW, sem precisar digitar `load`
- [ ] Botões do jogo com tamanho, lugar e transparência à escolha, e só os que o cart usa
- [ ] Jogo deitado ocupando a tela toda, com os botões por cima, se você quiser
- [ ] Mandar o cart para outro app e abrir um `.tico` recebido

**Pronto quando** você faz um jogo pequeno inteiro só no celular, do NEW ao RUN, com sprite, som e código, sem teclado nem mouse de verdade e sem errar botão.

### 6. Projeto num repo git

A tela de git está pronta, com PULL, COMMIT, PUSH, histórico, branches e conflitos, e serve qualquer servidor `https`: GitHub, GitLab, Codeberg ou um próprio (veja o [CHANGELOG](CHANGELOG.md#projeto-num-repo-git) e as telas no [plano](plan.md#a-tela-de-git)). No GitHub, o login é com um código digitado no site; nos outros servidores, com um token colado.

Conferir fora do computador de teste:

- [ ] O login com código no GitHub de verdade. Até aqui, só com um servidor que o imita. Se a tela disser "Device Flow is off", é a opção **Enable Device Flow** da página do app
- [ ] Um PC e um celular de verdade no mesmo repo do GitHub, trocando de branch e juntando. O PUSH com token para o GitHub já funcionou num uso real (25/12); o resto foi com dois "aparelhos" no mesmo PC e uma janela do tamanho de um celular, num servidor `https` de teste

Se fizer falta:

- [ ] Login com código no GitLab (17.3 ou mais novo). Pede outro app, registrado lá, e o token de lá vence em 2 horas, então o programa precisa renová-lo ([documentação](https://docs.gitlab.com/api/oauth2/)). Por enquanto, o GitLab entra com um token colado

A pasta (opcional). **Por padrão, tudo continua dentro do `.tico`.** Quem quiser abrir os arquivos em outro editor pede uma pasta de verdade:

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

### 20. Menu do jogo pelo código

Pedida em 29 de dezembro: APIs para o cart editar o próprio menu. Hoje o GAME MENU sai só da linha `menu:` do começo do código, e fica igual do início ao fim. Os nomes são separados por espaço, então um item não pode ter duas palavras, e o jogo só recebe o número do item escolhido, em `MENU(index)`.

- [ ] Decidir os nomes das funções e o formato delas, iguais em todas as linguagens
- [ ] Criar, trocar, tirar e reordenar itens com o jogo rodando, com nomes de mais de uma palavra
- [ ] Item desligado (aparece, mas não dá para escolher) e item com valor, como `SOM: LIGADO`, trocado com esquerda e direita
- [ ] Submenus, e abrir ou fechar o menu pelo código
- [ ] A linha `menu:` e o `MENU(index)` continuam valendo: um cart antigo funciona sem mudar nada
- [ ] Um limite de itens e de letras, e o menu volta ao da linha `menu:` quando o jogo recomeça
- [ ] Lua, JS, TypeScript, C e Rust primeiro, com os tipos no editor; depois as outras linguagens
- [ ] Funcionar também no jogo exportado e por toque, no celular
- [ ] `help`, página na wiki e um cart de exemplo

**Pronto quando** um jogo tem um menu de opções próprio, com volume e dificuldade, que muda enquanto ele roda, sem desenhar o menu à mão.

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

### 19. Wiki dentro do Ticotico

Pedida em 29 de dezembro, para o final. A wiki inteira se lê dentro do programa, sem internet e sem sair do cart: hoje, o `help` só escreve textos curtos no console, e o resto está no site.

- [ ] Uma tela de leitura, com a lista de páginas, busca, links entre elas e o caminho de volta
- [ ] As páginas saem dos mesmos arquivos da wiki do GitHub (etapa 16) e vêm dentro do programa, para um texto só servir aos dois lugares
- [ ] Os exemplos de código com as cores do editor, e um jeito de copiar um para o cart
- [ ] Abrir direto na página certa: do `help` no console e da palavra embaixo do cursor no editor de código
- [ ] Caber na tela de um celular e funcionar por toque
- [ ] Medir quanto o programa cresce, e decidir o que fica de fora no 3DS, no Switch e no Raspberry Pi sem sistema

**Pronto quando** dá para aprender a usar a vVPU, do começo ao primeiro exemplo rodando, sem abrir o navegador.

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
