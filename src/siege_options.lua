-- HD2-Addon: mods/hhz8135/siege_of_super_terra_options

local VERSION = '1.0.0'
local ffi = require('ffi')
ffi.cdef[[
void *GetModuleHandleA(const char *name);
void *GetProcAddress(void *module, const char *name);
typedef struct {
    const char *id, *label, *description;
    int32_t slider, initial, current;
} GuestLuaMenuRow;
typedef struct {
    uint32_t count, weight_max;
    const char *name, *mod_id;
    int (*read)(uint32_t, GuestLuaMenuRow *);
    void (*change)(uint32_t, double);
    void (*report)(uint32_t, uint32_t);
    uint32_t size, abi_version;
} GuestLuaMenuApi;
]]

local module = ffi.C.GetModuleHandleA('siege_of_super_terra.dll')
if module == nil then return end
local export = ffi.C.GetProcAddress(module, 'siege_of_super_terra_menu_v1')
if export == nil then return end
local bridge = ffi.cast('const GuestLuaMenuApi *(*)(void)', export)
local row = ffi.new('GuestLuaMenuRow[1]')
local progress = {}

local function listener(native, index, slider)
    return function(value)
        if slider and type(value) == 'number' then
            native.change(index, value)
        elseif not slider and type(value) == 'boolean' then
            native.change(index, value and 1 or 0)
        end
    end
end

local function register()
    local native = bridge()
    if native == nil then return false end
    -- Older bridges have nine rows and end at report. Check the prefix first.
    if native.count < 10 or native.size < ffi.sizeof('GuestLuaMenuApi') or native.abi_version ~= 1 then
        return true
    end
    if native.read(0, row) == -1 then return true end
    local menu = rawget(_G, 'ModOptionsMenu')
    if type(menu) ~= 'table' or menu.api ~= 1 or type(menu.register_option) ~= 'function' or
       type(menu.set) ~= 'function' or type(menu.on_change) ~= 'function' then return false end

    local ready, registered = 0, 0
    for index = 0, native.count - 1 do
        if native.read(index, row) ~= 1 then return false end
        local option = row[0]
        local id = ffi.string(option.id)
        local slider = option.slider ~= 0
        local state = progress[index] or {}
        progress[index] = state
        local why
        if not state.registered then
            local spec = {
                type = slider and 'slider' or 'toggle', label = ffi.string(option.label),
                mod = ffi.string(native.name), mod_id = ffi.string(native.mod_id),
                description = ffi.string(option.description),
                default = slider and option.initial or option.initial ~= 0,
            }
            if slider then spec.min, spec.max, spec.step = 0, native.weight_max, 1 end
            state.registered, why = menu.register_option(id, spec)
        end
        if state.registered and not state.synced then
            local value = slider and option.current or option.current ~= 0
            state.synced, why = menu.set(id, value)
        end
        if state.synced and not state.ready then
            state.ready, why = menu.on_change(id, listener(native, index, slider))
        end
        if why and why ~= state.error then
            print('[' .. ffi.string(native.name) .. ' ' .. VERSION .. '] ModOptionsMenu refused ' .. id .. ': ' .. tostring(why))
        end
        state.error = why
        if state.registered then registered = registered + 1 end
        if state.ready then ready = ready + 1 end
    end
    native.report(ready, registered)
    return ready == native.count
end

if register() then return end

-- Match Bingus addons that wait for MOM to publish its global. Restore only our own update hook.
local previous_update = update
local frames, done = 0, false
local function try_register(...)
    if not done then
        frames = frames + 1
        if frames % 60 == 1 and register() then
            done = true
            if update == try_register then update = previous_update end
        end
    end
    return previous_update(...)
end
update = try_register
