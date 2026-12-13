-- Meratakan tabel konfigurasi menjadi daftar { "path.bertitik", nilai }.
-- Dijalankan oleh config_lua.c; dipisah supaya logikanya bisa dites tanpa C.
--
-- flatten(root) -> entries, errors
--   entries: array berurut (diurutkan menurut path) berisi { path, nilai },
--            nilai bertipe number atau string
--   errors:  array pesan untuk key/nilai yang tidak bisa dipakai
local MAX_DEPTH = 8

local function flatten(root)
  local entries, errors = {}, {}

  local function walk(tbl, prefix, depth)
    if depth > MAX_DEPTH then
      errors[#errors + 1] = prefix .. ": tables are nested too deeply"
      return
    end

    local keys = {}
    for k in pairs(tbl) do keys[#keys + 1] = k end
    table.sort(keys, function(a, b) return tostring(a) < tostring(b) end)

    for _, k in ipairs(keys) do
      local path = (prefix == "") and tostring(k) or (prefix .. "." .. tostring(k))
      local v = tbl[k]

      if type(k) ~= "string" then
        errors[#errors + 1] = path .. ": keys must be names, not " .. type(k) .. "s"
      elseif type(v) == "table" then
        walk(v, path, depth + 1)
      elseif type(v) == "number" or type(v) == "string" then
        entries[#entries + 1] = { path, v }
      else
        errors[#errors + 1] = path .. ": unsupported value of type " .. type(v)
      end
    end
  end

  walk(root, "", 1)
  return entries, errors
end

return flatten
