-- Lua 5.1/LuaJIT regression with a synthetic sound block, no game data.
-- Run from the engine root: luajit tests/test_ios_sound_save.lua
if not getfenv then -- host Lua 5.2+ compatibility for this test only
    function getfenv(fn)
        local i = 1
        while true do
            local name, value = debug.getupvalue(fn, i)
            if not name then return _G end
            if name == "_ENV" then return value end
            i = i + 1
        end
    end
end
local original_pairs = pairs
log1 = function(s) print(s) end
dofile("android/gamedata/scripts/mobile_adapt.script")
local themes = {
    gamma = {class_id="looped_sound"},
    beta = {class_id="npc_sound", group_snd=true, played_id=5, can_play_group_sound=false},
    alpha = {class_id="actor_sound", played_id=9},
}
sound_theme = { theme = themes }
local function u16(n) return string.char(n % 256, math.floor(n / 256) % 256) end
local function reader(bytes)
    local r = { p=0, bytes=bytes }
    function r:r_tell() return self.p end
    function r:r_elapsed() return #self.bytes-self.p end
    function r:r_seek(n) assert(n>=0 and n<=#self.bytes); self.p=n end
    function r:r_u8()
        assert(self:r_elapsed()>=1, "short")
        self.p = self.p+1
        return string.byte(self.bytes,self.p)
    end
    function r:r_u16()
        assert(self:r_elapsed()>=2,"short")
        local lo, hi=self:r_u8(),self:r_u8()
        return lo+hi*256
    end
    function r:r_stringZ()
        local i=string.find(self.bytes,"\0",self.p+1,true)
        assert(i,"missing terminator")
        local v=string.sub(self.bytes,self.p+1,i-1);self.p=i;return v
    end
    return r
end
local function tail() return u16(1)..u16(4).."alpha\0"..u16(1)..u16(5)..u16(1).."gamma\0" end
local function block(prefix)
    local payload=prefix..tail()
    return payload..u16(#payload)
end
local ns = {}
function ns.actor_save(writer)
    local output = ""
    for _,v in pairs(sound_theme.theme) do
        if v.class_id ~= "looped_sound" then
            output=output..tostring(v.played_id).."\0"
            if v.group_snd then output=output..string.char(v.can_play_group_sound and 1 or 0) end
        end
    end
    writer.bytes=block(output)
    if writer.fail then error("test failure") end
end
function ns.actor_load(r)
    for _,v in pairs(sound_theme.theme) do
        if v.class_id ~= "looped_sound" then
            v.played_id=tonumber(r:r_stringZ())
            if v.group_snd then v.can_play_group_sound=r:r_u8()==1 end
        end
    end
    assert(r:r_u16()==1 and r:r_u16()==4 and r:r_stringZ()=="alpha")
    assert(r:r_u16()==1 and r:r_u16()==5 and r:r_u16()==1 and r:r_stringZ()=="gamma")
    local length=r:r_tell();assert(r:r_u16()==length)
    ns.sound_table={[4]=themes.alpha}
    ns.looped_sound={[5]={gamma=themes.gamma}}
end
xr_sound(ns)
local writer = {}
ns.actor_save(writer)
assert(writer.bytes==block("9\0".."5\0"..string.char(0)))
assert(pairs==original_pairs)
local first=writer.bytes
sound_theme.theme={alpha=themes.alpha, gamma=themes.gamma, beta=themes.beta}
ns.actor_save(writer)
assert(writer.bytes==first, "save order differs across table insertion order")
themes.alpha.played_id, themes.beta.played_id=1,2
local r=reader(first); ns.actor_load(r)
assert(r:r_elapsed()==0 and themes.alpha.played_id==9 and themes.beta.played_id==5)
assert(pairs==original_pairs)
local old=reader(block("5\0"..string.char(0).."9\0"))
ns.actor_load(old)
assert(old:r_elapsed()==0 and themes.alpha.played_id==nil and themes.beta.played_id==nil)
assert(ns.sound_table[4]==themes.alpha and ns.looped_sound[5].gamma==themes.gamma)
local broken=reader("9\0".."truncated")
themes.alpha.played_id=17
local ok=pcall(ns.actor_load,broken)
assert(not ok and broken:r_tell()==0 and themes.alpha.played_id==17)
assert(not pcall(ns.actor_save,{fail=true}))
assert(pairs==original_pairs)
print("sound save regression: canonical, reordered, legacy, truncated, exception cleanup passed")
