<p align="center"><img src="media/opening.gif" width="720" alt="A abertura do Ticotico: um passarinho chega voando e pousa no nome, em cima das palavras based on TIC-80"></p>

<p align="center"><a href="README.md">English</a> · <b>Português</b></p>

**Ticotico** é um computador de fantasia para fazer, jogar e compartilhar jogos pequenos. Ele é baseado no [TIC-80](https://github.com/nesbox/TIC-80), de Vadim Grigoruk (Nesbox) e colaboradores: a mesma tela de 240x136, 16 cores, 4 canais de som e editores de código, sprites, mapas, sons e música, com mais espaço para um código que cresce.

O nome vem do tico-tico, um passarinho que existe em quase todo o Brasil.

<p align="center"><img src="media/screens.png" width="726" alt="Quatro telas: o editor de código sugerindo funções, um cart rodando, o editor de sprites e a tela de git"></p>

## O que muda do TIC-80

| | No Ticotico |
| --- | --- |
| **Arquivos** | Um cart guarda vários arquivos, cada um na sua linguagem: dê `require` num arquivo Lua a partir do TypeScript e chame as funções dele |
| **Linguagens** | TypeScript, Lua 5.5, C e Rust, junto com as que o TIC-80 tem |
| **git** | Uma tela de git (ALT+7) com commit, histórico, branches, pull e push, no computador e no Android. Tiles e mapas aparecem como imagem, e os conflitos são resolvidos parte por parte. Ou o `project jogo` guarda o cart numa pasta de arquivos de texto, para o seu editor e o seu git |
| **Editor de código** | Sugestões enquanto você digita, tipos e erros conferidos pelo TypeScript, que o `install typescript` baixa, ou pelo LuaLS, se você o puser na pasta, buscar e substituir, ir para a definição |
| **Assistentes de IA** | `ticotico --mcp` é um servidor para o Claude e outros assistentes: eles criam um cart, desenham, rodam e veem a tela, enquanto você o tem aberto no editor |
| **Cópias de segurança** | O que você não salvou volta depois de uma queda, e `backup` abre qualquer um dos últimos 20 saves de um cart |
| **Prévia de animação** | P no editor de sprites toca o sprite escolhido e os seguintes enquanto você desenha, na velocidade que o cart vai usar |
| **Clock** | Um clock de 3,58 MHz, como nos consoles da época, para os carts que pedem. F10 mostra quanto dele o jogo gasta, e quanto da memória está em uso |
| **vVPU** | Milhares de vetores movidos e desenhados numa chamada só, em 64 KB próprios |
| **Visual** | Passarinho, abertura e paleta TICOTICO próprios. As outras paletas ficam no menu do editor de sprites |
| **Carts** | Salvos como `.tico`. Os `.tic` do TIC-80 abrem como estão |

## Baixar

Tudo fica na página da [última versão](https://github.com/pessoa736/ticotico/releases/latest):

| Sistema | Arquivo |
| --- | --- |
| Windows | [ticotico-windows.zip](https://github.com/pessoa736/ticotico/releases/latest/download/ticotico-windows.zip) |
| Linux | [x64](https://github.com/pessoa736/ticotico/releases/latest/download/ticotico-linux.zip) · [arm64](https://github.com/pessoa736/ticotico/releases/latest/download/ticotico-linux-arm64.zip) |
| macOS | [Apple Silicon](https://github.com/pessoa736/ticotico/releases/latest/download/ticotico-macos-arm64.zip) · [Intel](https://github.com/pessoa736/ticotico/releases/latest/download/ticotico-macos-intel.zip) |
| Android | [ticotico-android.apk](https://github.com/pessoa736/ticotico/releases/latest/download/ticotico-android.apk) |
| Página web | [ticotico-html.zip](https://github.com/pessoa736/ticotico/releases/latest/download/ticotico-html.zip) |

Os programas não têm assinatura da Microsoft nem da Apple, então o sistema pode avisar na primeira vez. No Windows, escolha *Mais informações* e *Executar assim mesmo*. No macOS, abra o programa, feche o aviso e escolha *Abrir Mesmo Assim* em Ajustes do Sistema, Privacidade e Segurança.

## Primeiros passos

1. Abra o Ticotico e digite `new ts` para começar em TypeScript, ou `new lua` para Lua.
2. Aperte ESC para ir aos editores, e F1 a F5 para passar por código, sprites, mapa, sons e música.
3. Aperte CTRL+R para rodar o cart, e ESC para voltar.
4. Digite `save meujogo` no console. `folder` abre a pasta onde ele ficou.

`help` lista o resto, e `help files`, `help vpu` e `help hotkeys` explicam o que é novo (em inglês). Este é um cart inteiro, com um arquivo em TypeScript e outro em Lua:

```ts
// script: ts
// clock:  3.58

const wave = require("wave")
let t: number = 0

function TIC(): void {
	cls(0)
	for(let i = 0; i < 30; i++)
		circ(i * 8 + 4, 68 + wave.height(i, t) * 40, 3, 1 + i % 12)
	t++
}
// @@@ file: wave.lua
function height(i, t)
	return math.sin(i / 4 + t / 20)
end
```

Carts em C são compilados pelo [clang](https://clang.llvm.org) do seu computador, e os em Rust pelo [rustc](https://rustup.rs), depois de `rustup target add wasm32-unknown-unknown`. No Android, os dois vêm dentro do app. O cart compilado roda em qualquer lugar, sem compilador.

## Os carts e o TIC-80

- Todo cart do TIC-80 deve rodar aqui do mesmo jeito. Se algum não rodar, é um bug: [conte para a gente](https://github.com/pessoa736/ticotico/issues).
- Um cart que só usa o que o TIC-80 tem também roda lá: `save meujogo.tic` grava com a extensão antiga.
- Vários arquivos, TypeScript, Lua 5.5, C, Rust, o clock e a vVPU só existem aqui. O `export` faz um jogo com o jogador do próprio Ticotico, então tudo isso roda nele. Ele também junta os arquivos num script só quando são todos Lua 5.3 ou todos JavaScript, e transforma um cart em C ou Rust num cart WASM, então o cart que vai dentro também roda no TIC-80.
- Um cart não vê nada do seu computador: nenhum arquivo fora do cart, nenhum comando e nenhuma rede.

## Compilar

```
git clone --recursive https://github.com/pessoa736/ticotico && cd ticotico/build
cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_WITH_ALL=On -DUSE_GLES2=On -DCMAKE_POLICY_VERSION_MINIMUM=3.5 .. && cmake --build . --parallel
```

Isto é para Linux. O [BUILD.md](BUILD.md) (em inglês) tem os pacotes para instalar antes, e também Windows, macOS, FreeBSD, Raspberry Pi e os outros.

## Ajuda e ideias

Conte um problema ou sugira algo nas [issues](https://github.com/pessoa736/ticotico/issues). Um problema que também acontece no TIC-80 fica melhor [lá](https://github.com/nesbox/TIC-80/issues), onde ajuda todo mundo. A API que os dois têm em comum está na [wiki do TIC-80](https://github.com/nesbox/TIC-80/wiki).

O que está planejado fica no [roadmap](https://github.com/pessoa736/ticotico/blob/doc/ROADMAP.md), e o que já foi feito, no [changelog](https://github.com/pessoa736/ticotico/blob/doc/CHANGELOG.md).

## Créditos e licença

O Ticotico existe porque o TIC-80 existe. O TIC-80 é feito pelo [Nesbox](https://github.com/nesbox) e por [estas pessoas](README.md#credits-and-license). Se você gosta dele, [apoie](https://nesbox.itch.io/tic80).

Os dois estão sob a [licença MIT](LICENSE). As licenças das bibliotecas de dentro estão em [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) e na pasta [LICENSES](LICENSES).
