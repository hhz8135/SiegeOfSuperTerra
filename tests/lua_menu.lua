assert(jit and jit.version:match('^LuaJIT'))

local original_update = function(a, b) return a, b end
_G.update = original_update

function verify_guest_menu()
    assert(_G.update ~= original_update, 'retry while ModOptionsMenu is missing')
    local specs, values, listeners, attempts = {}, {}, {}, {}
    local prefix = 'siege_of_super_terra.'
    local delayed = prefix .. 'outpost_enabled'
    local restart = '修改后需重启游戏生效。'
    local expected = {
        patrol_weight = {'巡逻队权重', '客串巡逻队刷新权重（重型护卫取一半）。' .. restart, 8},
        encounter_weight = {'增援权重', '客串增援编成刷新权重。' .. restart, 3},
        outpost_enabled = {'据点客串守军', '是否在敌方据点中混入客串势力守军。' .. restart, true},
        enable_bugs = {'生成终结族（虫族）', '允许在非虫族战场客串生成终结族单位。' .. restart, true},
        enable_bots = {'生成机器人（生化人）', '允许在非机器人战场客串生成机器人单位。' .. restart, true},
        enable_squids = {'生成光能族', '允许在非光能战场客串生成光能族单位。' .. restart, true},
        enable_heavy = {'生成重甲单位', '允许客串生成冲锋虫、巨型浩克、收割者、血肉巨兽及重型巡逻队。' .. restart, true},
        carrier_switch = {'跨阵营增援载具切换',
            '机器人增援使用运输船、光能族使用跃迁舰、虫族使用虫洞。保存后下一次增援生效。', true},
        mixed_reinforce_waves = {'增援波次交替刷出',
            '关闭时每次增援整波保持单一势力；开启时同一场增援可交替刷出不同势力（单艘载具仍保持纯单族）。保存后下一次增援生效。', false},
        unify_faction = {'统一敌方阵营（禁止内斗）',
            '单人或房主开启后，新生成的三族敌人会将其他敌族视为友军，并保留原有阵营归属。保存后对新生成单位生效。', false},
    }
    _G.ModOptionsMenu = {
        api = 1,
        register_option = function(id, spec)
            attempts[id] = (attempts[id] or 0) + 1
            if id == delayed and attempts[id] == 1 then return false, 'fixture: try again' end
            assert(not specs[id], 'duplicate registration')
            assert(id:sub(1, #prefix) == prefix and spec.mod == '泰拉围城：全敌降临')
            assert(spec.mod_id == 'hhz8135.siege-of-super-terra')
            local row = assert(expected[id:sub(#prefix + 1)], 'unexpected option ' .. id)
            assert(spec.label == row[1] and spec.description == row[2] and spec.default == row[3])
            if type(row[3]) == 'number' then
                assert(spec.type == 'slider' and spec.min == 0 and spec.max == 30 and spec.step == 1)
            else
                assert(spec.type == 'toggle')
                assert(spec.min == nil and spec.max == nil and spec.step == nil)
            end
            specs[id] = spec
            return true
        end,
        set = function(id, value)
            assert(not listeners[id] and specs[id], 'sync the INI before attaching the callback')
            assert(type(value) == (specs[id].type == 'toggle' and 'boolean' or 'number'))
            values[id] = value
            return true
        end,
        on_change = function(id, callback)
            assert(values[id] ~= nil and not listeners[id], 'one listener per option')
            listeners[id] = callback
            return true
        end,
    }
    for _ = 1, 180 do
        local a, b = _G.update(12, 34)
        assert(a == 12 and b == 34)
    end
    assert(_G.update == original_update and attempts[delayed] == 2)
    local count = 0
    for key in pairs(expected) do
        assert(listeners[prefix .. key], 'missing callback for ' .. key)
        count = count + 1
    end
    assert(count == 10)
    assert(values[prefix .. 'patrol_weight'] == 13 and values[prefix .. 'encounter_weight'] == 7)
    assert(values[prefix .. 'carrier_switch'] == true and values[prefix .. 'unify_faction'] == true)
    assert(values[prefix .. 'mixed_reinforce_waves'] == false and values[prefix .. 'enable_heavy'] == true)
    listeners[prefix .. 'patrol_weight'](17)
    listeners[prefix .. 'carrier_switch'](false)
    listeners[prefix .. 'mixed_reinforce_waves'](true)
    listeners[prefix .. 'enable_heavy'](false)
    listeners[prefix .. 'unify_faction'](false)
    listeners[prefix .. 'unify_faction'](1) -- reject a number for a Lua toggle
end
