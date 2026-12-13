local config = ...
vim.opt.swapfile = false
vim.opt.undofile = false
vim.opt.exrc = false
vim.opt.modeline = false
vim.opt.laststatus = 0
vim.opt.showmode = true
if config ~= '' and vim.fn.filereadable(config) == 1 then
  local ok, err = pcall(dofile, config)
  if not ok then
    vim.rpcnotify(1, 'config_error', tostring(err))
    return
  end
end
local api = vim.api
local buf, generation, tick
Hype = {}
function Hype.sync(serial)
  if not buf then return end
  if api.nvim_get_current_buf() ~= buf then
    vim.rpcnotify(1, 'foreign')
    return
  end
  local changed = api.nvim_buf_get_changedtick(buf)
  local text = false
  if tick ~= changed then
    text = table.concat(api.nvim_buf_get_lines(buf, 0, -1, true), '\n')
    tick = changed
  end
  local pos = api.nvim_win_get_cursor(0)
  local before = api.nvim_buf_get_lines(buf, 0, pos[1], true)
  before[#before] = before[#before]:sub(1, pos[2])
  vim.rpcnotify(1, 'sync', generation, serial or 0, text,
    vim.str_utfindex(table.concat(before, '\n'), 'utf-16'))
end
function Hype.input(keys, serial)
  api.nvim_feedkeys(api.nvim_replace_termcodes(keys,true,false,true), 'mt', false)
  local id = generation
  -- A scheduled callback can run before feedkeys drains the typeahead queue.
  local function acknowledge()
    if generation ~= id then return end
    if vim.fn.getchar(1) ~= 0 then vim.defer_fn(acknowledge, 1) else Hype.sync(serial) end
  end
  vim.defer_fn(acknowledge, 1)
end
function Hype.load(id, text, offset)
  if api.nvim_get_mode().mode ~= 'n' then vim.cmd('stopinsert') end
  local old = buf
  buf = api.nvim_create_buf(false, true)
  generation = id
  api.nvim_set_current_buf(buf)
  if old and api.nvim_buf_is_valid(old) then api.nvim_buf_delete(old, {force=true}) end
  api.nvim_buf_set_name(buf, 'hype://' .. id .. '.md')
  local opts = vim.bo[buf]
  opts.buftype = 'acwrite'
  opts.swapfile = false
  opts.undolevels = -1
  local lines = vim.split(text, '\n', {plain=true})
  api.nvim_buf_set_lines(buf, 0, -1, false, lines)
  opts.undolevels = -123456
  opts.modified = false
  tick = api.nvim_buf_get_changedtick(buf)
  for row, line in ipairs(lines) do
    local length = vim.str_utfindex(line, 'utf-16')
    if offset <= length then
      api.nvim_win_set_cursor(0, {row, vim.str_byteindex(line, 'utf-16', math.max(offset,0), false)})
      break
    end
    offset = offset - length - 1
  end
  api.nvim_create_autocmd({'TextChanged','TextChangedI','TextChangedP','CursorMoved','CursorMovedI'}, {
    buffer=buf, callback=function() Hype.sync() end
  })
  api.nvim_create_autocmd('BufWriteCmd', {buffer=buf, callback=function()
    Hype.sync()
    vim.rpcnotify(1,'save',id)
    opts.modified = false
  end})
  opts.filetype = 'markdown'
end
vim.cmd([[cnoreabbrev <expr> q getcmdtype() == ':' && getcmdline() == 'q' ? 'HypeQuit' : 'q']])
api.nvim_create_user_command('HypeQuit', function()
  Hype.sync()
  vim.rpcnotify(1,'quit')
end, {})
vim.rpcnotify(1, 'hype_ready')
