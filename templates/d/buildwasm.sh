#!/bin/sh
make clean
make
ticotico --fs . --cmd 'load wasmdemo.wasmp & import binary cart.wasm & run & exit'
