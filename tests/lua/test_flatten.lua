-- Dipakai: lua tests/lua/test_flatten.lua src/config/flatten.lua
local flatten = dofile(arg[1] or "src/config/flatten.lua")

local function check(cond, msg)
  if not cond then
    io.stderr:write("FAIL: " .. msg .. "\n")
    os.exit(1)
  end
end

local function contains(list, needle)
  for _, s in ipairs(list) do
    if s:find(needle, 1, true) then return true end
  end
  return false
end

-- 1. tabel bersarang diratakan menjadi path bertitik, urutan deterministik
local e, errs = flatten({
  theme = { radius = 14, colors = { bg = "#141b1e" } },
  scale = 1.75,
})
check(#errs == 0, "no errors for a valid table")
check(#e == 3, "three entries")
check(e[1][1] == "scale" and e[1][2] == 1.75, "scale first")
check(e[2][1] == "theme.colors.bg" and e[2][2] == "#141b1e", "nested color")
check(e[3][1] == "theme.radius" and e[3][2] == 14, "nested number")

-- 2. tabel kosong dan tabel di dalam tabel kosong
e, errs = flatten({})
check(#e == 0 and #errs == 0, "empty table")
e, errs = flatten({ theme = { colors = {} } })
check(#e == 0 and #errs == 0, "empty nested tables")

-- 3. nilai yang tidak didukung dilaporkan dengan path-nya, entri lain tetap ada
e, errs = flatten({
  scale = 1,
  flag = true,
  callback = function() end,
  theme = { radius = 3, nothing = nil },
})
check(#e == 2, "supported entries survive")
check(#errs == 2, "two unsupported values")
check(contains(errs, "flag: unsupported value of type boolean"), "boolean reported")
check(contains(errs, "callback: unsupported value of type function"), "function reported")

-- 4. kunci non-string (array) dilaporkan
e, errs = flatten({ theme = { 10, 20 } })
check(#e == 0 and #errs == 2, "array keys rejected")
check(contains(errs, "theme.1: keys must be names"), "numeric key reported")

-- 5. batas kedalaman
local deep = { v = 1 }
for _ = 1, 12 do deep = { n = deep } end
e, errs = flatten(deep)
check(#e == 0 and #errs == 1 and contains(errs, "nested too deeply"), "depth limit")

-- 6. urutan penulisan tidak memengaruhi hasil
local a = flatten({ b = 1, a = 2, c = { y = 3, x = 4 } })
local b = flatten({ c = { x = 4, y = 3 }, a = 2, b = 1 })
check(#a == #b, "same size")
for i = 1, #a do
  check(a[i][1] == b[i][1] and a[i][2] == b[i][2], "same order at " .. i)
end

-- 7. konfigurasi yang sebenarnya: contoh yang dikirim bersama daemon
if arg[2] then
  local cfg = dofile(arg[2])
  check(type(cfg) == "table", "example returns a table")
  local ex, ex_errs = flatten(cfg)
  check(#ex_errs == 0, "example has no flatten errors")
  check(#ex > 30, "example lists many keys")
end

print("flatten: all tests passed")
