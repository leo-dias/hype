local config = ...
vim.opt.swapfile = false
vim.opt.undofile = false
vim.opt.exrc = false
vim.opt.modeline = false
vim.opt.laststatus = 0
vim.opt.ruler = false
vim.opt.showmode = false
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
local function offset(row, col)
  local before = api.nvim_buf_get_lines(buf, 0, row, true)
  before[#before] = before[#before]:sub(1, col)
  return vim.str_utfindex(table.concat(before, '\n'), 'utf-16')
end
local function selection(cursor)
  local mode = vim.fn.mode()
  if mode ~= 'v' and mode ~= 'V' and mode ~= '\022' then return {{cursor,cursor}} end
  local spans = vim.fn.getregionpos(vim.fn.getpos('v'),vim.fn.getpos('.'),{type=mode})
  local ranges = {}
  for _, span in ipairs(spans) do
    local a,b = span[1],span[2]
    local line = api.nvim_buf_get_lines(buf,b[2]-1,b[2],true)[1]
    local last = b[3]
    while last < #line and line:byte(last+1) >= 128 and line:byte(last+1) < 192 do last=last+1 end
    table.insert(ranges,{offset(a[2],a[3]-1),offset(b[2],last)})
  end
  if mode ~= '\022' and #ranges > 0 then return {{ranges[1][1],ranges[#ranges][2]}} end
  return ranges
end
function Hype.replace(id,text,serial)
  if generation ~= id or api.nvim_get_current_buf() ~= buf then return end
  local pos = api.nvim_win_get_cursor(0)
  vim.cmd('silent! normal! ' .. string.char(27))
  api.nvim_buf_set_lines(buf,0,-1,false,vim.split(text,'\n',{plain=true}))
  pos[1] = math.min(pos[1],api.nvim_buf_line_count(buf))
  api.nvim_win_set_cursor(0,pos)
  Hype.sync(serial)
end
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
  local cursor = offset(pos[1],pos[2])
  vim.rpcnotify(1, 'sync', generation, serial or 0, text, cursor, selection(cursor))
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
function Hype.paste(id, text, serial)
  if generation ~= id or api.nvim_get_current_buf() ~= buf then return end
  api.nvim_paste(text, true, -1)
  Hype.sync(serial)
end
local function move(lines, offset)
  for row, line in ipairs(lines) do
    local length = vim.str_utfindex(line, 'utf-16')
    if offset <= length then
      api.nvim_win_set_cursor(0, {row, vim.str_byteindex(line, 'utf-16', math.max(offset,0), false)})
      return
    end
    offset = offset - length - 1
  end
end
function Hype.move(id, offset, serial)
  if generation ~= id or api.nvim_get_current_buf() ~= buf then return end
  move(api.nvim_buf_get_lines(buf,0,-1,true), offset)
  Hype.sync(serial)
end
function Hype.load(id, text, offset)
  -- Queue Escape before any typing in the replacement buffer. Executing it
  -- recursively with feedkeys('x') restores the previous Insert mode.
  if api.nvim_get_mode().mode ~= 'n' then api.nvim_feedkeys(string.char(27), 'nt', false) end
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
  move(lines, offset)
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
