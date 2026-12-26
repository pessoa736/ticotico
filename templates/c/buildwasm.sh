#!/bin/sh
make clean
make
ticotico --fs . --cmd 'load wasmdemo.wasmp & import binary build/cart.wasm & run & exit'
