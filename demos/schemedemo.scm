;; title:   game title
;; author:  game developer, email, etc.
;; desc:    short description
;; site:    website link
;; license: MIT License (change this to your license of choice)
;; version: 0.1
;; script:  scheme

(define-macro (inc! x dx) `(set! ,x (+ ,x ,dx)))

(define t 0)
(define x 96)
(define y 24)

(define (TIC)
  (if (t80::btn 0) (inc! y -1))
  (if (t80::btn 1) (inc! y 1))
  (if (t80::btn 2) (inc! x -1))
  (if (t80::btn 3) (inc! x 1))

  (t80::cls 13)
  (t80::spr (+ 1 (* (quotient (modulo t 60) 30) 2)) x y 14 3 0 0 2 2)
  (t80::print "HELLO WORLD!" 84 84)
  (inc! t 1))

;; <TILES>
;; 001:eeeeeeeeeeeeee00eeeee0ddeeee0000eeee0dddeeee0ccceeee0000eee0888d
;; 002:eeeeeeee000eeeeedd00eeee0ddd0eeed000d0eec0c0c0330000d330cccccd0e
;; 003:eeeeeeeeeeeeee00eeeee0ddeeee0000eeee0dddeeee0ccceeee0000eee0888d
;; 004:eeeeeeee000eeeeedd00eeee0ddd0eeed000d033c0c0c3300000d30ecccccd33
;; 017:ee088888e0f888f80f8f8f8f0ff8f8f800fff8ffff0ffff00ee00000eeeeee0e
;; 018:0cccc0ee80cccd0e80cccd0ef0cccd0e0ccdd0eeddd00eee000eeeeee0eeeeee
;; 019:ee088888e0f888f80f8f8f8f0ff8f8f800fff8ffff0ffff00ee00000eeeeee0e
;; 020:0cccc0ee80cccd0e80cccd0ef0cccd0e0ccdd0eeddd00eee000eeeeee0eeeeee
;; </TILES>

;; <WAVES>
;; 000:00000000ffffffff00000000ffffffff
;; 001:0123456789abcdeffedcba9876543210
;; 002:0123456789abcdef0123456789abcdef
;; </WAVES>

;; <SFX>
;; 000:000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000304000000000
;; </SFX>

;; <PALETTE>
;; 000:0b07095a0c1fd6141ff7961aefd48abcbd4e6f7d2e15323c8b32161f7480ff6f4e48b3c5fdf9efc9b8a38b7466362528
;; </PALETTE>

;; <TRACKS>
;; 000:100000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
;; </TRACKS>
