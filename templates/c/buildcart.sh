#!/bin/sh
rm -f game.tic
make clean
make
ticotico --fs . --cmd 'load wasmdemo.wasmp & import binary build/cart.wasm & save game.tic & exit'
ticotico --fs . --cmd 'load game.tic & run & exit'
