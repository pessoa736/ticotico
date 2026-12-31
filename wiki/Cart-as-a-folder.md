A cart is one `.tico` file. If you like to write code in another editor, or to use git yourself, keep it in a folder of text files instead:

```
project mygame
```

If `mygame` has no cart yet, the open cart goes there. If it has one, it opens. From then on that folder is the open cart.

```
mygame/
  main.lua          the header and the main code
  enemy.lua         one file for each other file of the cart
  assets/
    tiles.txt       one tile on each line
    map.txt         one row of the map on each line
    ...             the palette and the sounds
```

- CTRL+S writes the files that changed, and only those.
- When another program changes a file, the cart loads again in about a second. If you have changes that are not saved, Ticotico asks first.
- A new `.lua` file, or one in another language, becomes a file of the cart. Files with other names, such as `README.md` or `LICENSE`, are left alone.
- Every save that changes something keeps the version before it. `backup` lists them.
- `save mygame` makes one `mygame.tico` again, and the folder stays as it was.

You can also open the folder from a terminal: `ticotico mygame`, or `ticotico .` inside it.

## With git

The folder is ready for git: `.gitattributes` keeps the line ends the same on every system, and `.gitignore` leaves out the module that a C or Rust cart compiles to.

```sh
cd mygame
git init && git add . && git commit -m "First version"
```

`git pull` can run with the cart open. If it stops at a conflict, Ticotico says which file has it, and neither reads the folder nor saves over it until you finish the merge.

The [git screen](Git) keeps a repository of its own, away from this folder. Use one or the other for the same cart.
