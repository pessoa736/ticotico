// title:   game title
// author:  game developer, email, etc.
// desc:    short description
// site:    website link
// license: MIT License (change this to your license of choice)
// version: 0.1
// script:  miniscript

t=0
x=96
y=24

// map() remap callback in MiniScript receives (tile,x,y) and returns tile or [tile,flip,rotate].

TIC=function
    if tic80.btn(0) then outer.y-=1
    if tic80.btn(1) then outer.y+=1
    if tic80.btn(2) then outer.x-=1
    if tic80.btn(3) then outer.x+=1

    tic80.cls 13
    tic80.spr 1+floor((t%60)/30)*2, x, y, 14, 3, 0, 0, 2, 2
    tic80.print "HELLO WORLD!", 84, 84
    outer.t+=1
end function

// <TILES>
// 001:eeeeeeeeeeeeee00eeeee0ddeeee0000eeee0dddeeee0ccceeee0000eee0888d
// 002:eeeeeeee000eeeeedd00eeee0ddd0eeed000d0eec0c0c0330000d330cccccd0e
// 003:eeeeeeeeeeeeee00eeeee0ddeeee0000eeee0dddeeee0ccceeee0000eee0888d
// 004:eeeeeeee000eeeeedd00eeee0ddd0e33d000d330c0c0c00e0000d330cccccd0e
// 017:ee088888e0f888f80f8f8f8f0ff8f8f800fff8ffff0ffff00ee00000eeeeee0e
// 018:0cccc0ee80cccd0e80cccd0ef0cccd0e0ccdd0eeddd00eee000eeeeee0eeeeee
// 019:ee088888e0f888f80f8f8f8ffff8f8f8f0fff8ff000ffff0eee00000eeeeee0e
// 020:0cccc0ee80cccd0e80cccd0ef0cccd0e0ccdd0eeddd00eee000eeeeee0eeeeee
// </TILES>

// <WAVES>
// 000:00000000ffffffff00000000ffffffff
// 001:0123456789abcdeffedcba9876543210
// 002:0123456789abcdef0123456789abcdef
// </WAVES>

// <SFX>
// 000:000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000304000000000
// </SFX>

// <PALETTE>
// 000:0b07095a0c1fd6141ff7961aefd48abcbd4e6f7d2e15323c8b32161f7480ff6f4e48b3c5fdf9efc9b8a38b7466362528
// </PALETTE>

// <TRACKS>
// 000:100000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
// </TRACKS>
