-- title:  menu demo
-- author: Ticotico
-- desc:   a game with its own options in the GAME MENU
-- script: lua

-- ESC and GAME MENU open the menu, and so does the button X here (the key A).
-- The items are numbers the cart chooses, from 0 to 63, and they show in that
-- order.
local NEW,SOUND,LEVEL,MORE=0,1,2,3
local COLOR,BEST,FORGET=10,11,12

local SPEED={1,1.6,2.4}
local COLORS={11,5,2}

local x,fx,fy,score,over

local function start()
	x,fx,fy,score,over=108,120,0,0,false
end

local function best()
	-- an item that is only a text: off, so the cursor goes past it
	menuset(BEST,"BEST SCORE: "..pmem(0),"",-1,MORE,false)
	menuset(FORGET,"FORGET IT","",-1,MORE,pmem(0)>0)
end

function BOOT()
	menuset(NEW,"NEW GAME")
	-- what an item can be, and which one it is at: pmem kept them
	menuset(SOUND,"SOUND VOLUME","OFF|1|2|3|4|5",pmem(1)>0 and pmem(1)-1 or 3)
	menuset(LEVEL,"DIFFICULTY","EASY|NORMAL|HARD",pmem(2))
	-- with others inside, it opens them
	menuset(MORE,"MORE...")
	menuset(COLOR,"COLOR","BLUE|GREEN|RED",pmem(3),MORE)
	best()
	start()
end

-- the player chose an item, or changed its value
function MENU(i)
	if i==NEW then start()
	elseif i==SOUND then pmem(1,menuget(SOUND)+1)
	elseif i==LEVEL then pmem(2,menuget(LEVEL))
	elseif i==COLOR then pmem(3,menuget(COLOR))
	elseif i==FORGET then
		pmem(0,0) best()
		menuopen(MORE) -- the menu again, instead of the game
	end
end

function beep()
	sfx(0,"C-5",8,0,menuget(SOUND)*3)
end

function TIC()
	if btnp(6) then menuopen() end

	if over then
		if btnp(4) then start() end
	else
		if btn(2) then x=math.max(x-3,0) end
		if btn(3) then x=math.min(x+3,216) end
		fy=fy+SPEED[menuget(LEVEL)+1]*(1+score/20)
		if fy>124 then
			if fx>=x-4 and fx<=x+28 then
				score=score+1
				fx,fy=math.random(8,232),0
				beep()
			else
				over=true
				if score>pmem(0) then pmem(0,score) best() end
			end
		end
	end

	cls(0)
	rect(x,128,24,4,COLORS[menuget(COLOR)+1])
	circ(fx,fy,3,4)
	print("SCORE "..score,4,4,12)
	print("ESC: MENU",186,4,14)
	if over then print("BUTTON A (Z) TO TRY AGAIN",45,60,12) end
end

-- <WAVES>
-- 000:00000000ffffffff00000000ffffffff
-- 001:0123456789abcdeffedcba9876543210
-- 002:0123456789abcdef0123456789abcdef
-- </WAVES>

-- <SFX>
-- 000:000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000304000000000
-- </SFX>

-- <PALETTE>
-- 000:0b07095a0c1fd6141ff7961aefd48abcbd4e6f7d2e15323c8b32161f7480ff6f4e48b3c5fdf9efc9b8a38b7466362528
-- </PALETTE>

-- <TRACKS>
-- 000:100000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
-- </TRACKS>
