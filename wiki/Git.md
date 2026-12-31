Ticotico keeps the versions of a cart in a git repository, on GitHub or on any other server with an `https` address. It works on computers and on Android, with nothing else to install. The web version doesn't have it.

## The first time

1. Make an empty repository on GitHub.
2. Open the cart and press ALT+7.
3. Type the address, such as `https://github.com/you/game`. The screen writes it in the cart, in a `repo:` line, and that is what links the two.
4. Write a message and press COMMIT. The first time, it asks for the name and e-mail that go in the commits. They are public in a public repository.
5. Press PUSH. The screen shows a code: COPY AND OPEN copies it and opens the page of GitHub where you type it. Once you authorize there, the PUSH goes on by itself.

To bring the cart to another device, type `git clone https://github.com/you/game` in the console there.

## The four tabs

- **CHANGES** shows what changed since the last commit: lines of code, tiles, rows of the map, sounds. PULL brings what is on the server and joins it with yours.
- **HISTORY** has the commits. OPEN THIS VERSION opens an old one, without saving over the cart.
- **BRANCHES** has the lines of versions. NEW starts one, SWITCH goes to another, MERGE joins its commits to the one in use, and DELETE takes one out, first from this device and, the second time, from the server.
- **CONFLICTS** has what changed on both sides, side by side. Choose with KEEP, then press FINISH MERGE.

COMMIT and PULL also save the cart file. CTRL+S saves it without a commit.

In the console: `git clone`, `git commit`, `git pull`, `git push`, `git branch`, `git switch` and `git merge`.

## Your login

- The login by a code is for GitHub. It asks for public repositories only, or for the private ones too when the cart's is private. You can take it back at any time in GitHub, in Settings > Applications.
- For other servers, or to give access to one repository only, use the TOKEN button and paste a token.
- The login stays in your folder, in `.local/git.txt`, without encryption. It goes only to its own server and never into the cart. SIGN OUT, in the LOGIN box, erases it.

## What is in the repository

Text: one file for each file of code, and `assets/` with the tiles, the map, the palette and the sounds. So GitHub shows what changed, and two people can work on different tiles without a conflict. The compiled module of a C cart stays out.

To have these same files in a folder, and use git and an editor of yours, see [[Cart as a folder|Cart-as-a-folder]].
