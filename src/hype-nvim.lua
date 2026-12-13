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
vim.rpcnotify(1, 'hype_ready')
