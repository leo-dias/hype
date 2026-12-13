# Neovim editing in Hype for macOS

Use real Neovim for Vim editing in both the single-slide editor and the full Markdown editor. Keep Hype's graphical layout, preview, presentation controls and document model. No external terminal or separate editor window.

## Editing

Proposed default: an opt-in **Vim editing** switch in Hype's file menu, remembered on this Mac. Enabling it starts in Normal mode. Show the current mode and Neovim's command/search prompt, results and errors in the editor. Support native motions, counts, operators, text objects, visual selections, registers, macros, search, substitution, undo/redo and physical Control chords. Preserve mouse positioning, scrolling and Unicode input.

Hype owns Tab and Shift+Tab in every mode, even with custom mappings. Both use the existing focus switch between the editor and thumbnails. Preserve the cursor on return. Escape cancels a Vim command or returns to Normal mode inside the editor. Outside it Hype handles keys normally. Command shortcuts, including presentation, save and media paste, stay with Hype. Plain keys such as `?` belong to Neovim while editing.

**Settings clarification:** Expose the opt-in as **Settings → Use Vim keybindings**, reachable from the file menu, off by default and persisted per macOS user. Apply it immediately in both editors. Turning it off restores standard editing without restarting Hype.

## Isolation and configuration

Run a private Neovim instance per Hype window with clean defaults, no shared user startup files, plugins, history, swap or project-local configuration. Use private state paths. If `~/.config/hype/nvim/init.lua` exists, source it once after clean startup. This is trusted executable Lua for Hype alone; never search the deck directory for configuration. Allow mappings, options and autocommands. Restart Vim editing to reload. Document an example mapping and how to recover by renaming the file. On configuration error show the error and restart clean without that file.

## Integration and data safety

Use an embedded Neovim UI and asynchronous communication with Qt. The builder chooses transport and rendering details. Hype owns the deck file. Edit an in-memory Markdown buffer containing only the current slide in Visual mode or the whole document in Markdown mode. Route `:w` to Hype save and `:q` back to Hype editing. This is an editing surface, not a general-purpose Neovim workspace: unrelated files, split windows, terminal buffers and plugin-specific interfaces are outside scope. Never import another buffer into the deck.

Apply changes through the same deck edit paths as the existing editors so preview, autosave and recovery stay current. Flush pending edits before changing slide, switching editors, saving, exporting, presenting, disabling Vim or closing. Reject stale updates across these transitions. Preserve Vim undo within a buffer, reset it when replacing the editing context, and keep Hype's document history. A failed startup or crash must leave the latest synchronized text editable in the standard editor and show a visible error.

## Proposed interaction details

- `u` and Control+R use Vim history. Command+Z and Command+Shift+Z use Hype history. If a document undo or redo replaces the active text, reset buffer history to that text so stale edits cannot reappear.
- Apply toolbar formatting through Neovim as one undoable operation. Format character and line selections as contiguous ranges; for block selections apply inline formatting per selected row and line formatting once per affected line.
- `:q` returns just this window to the standard editor until re-enabled or reopened. Only the menu switch changes the saved preference.

## Delivery and checks

Add Neovim to the Homebrew formula and locate it from Finder as well as the shell. Test clean startup despite a conflicting personal config, Hype-only mappings and broken configs. Exercise both editors, keyboard focus in each mode, Command shortcuts, live preview, Unicode edits, undo, rapid slide changes, save/reopen and process failure. Run the existing suite and test the packaged app before releasing through the tap.
