# Changelog
All notable changes to this project will be documented in this file.
This project adheres to [Semantic Versioning](http://semver.org/).




## [1.20.0 / 5.75.0] - 2027-??-??

### Added
- added per-process `DropAdminRights` overrides in Sandbox Options > Advanced Options > Miscellaneous. The first exemption also exempts `start.exe` unless it already has a rule [#5637](https://github.com/sandboxie-plus/Sandboxie/pull/5637)
- added Czech translations for SandMan and the Sandboxie-Plus installer [#5800](https://github.com/sandboxie-plus/Sandboxie/pull/5800) (thanks vrablikr-max)
- added a compatibility rule to prevent migration of VMware virtual disk files when creating linked clones [#5803](https://github.com/sandboxie-plus/Sandboxie/issues/5803) [#5804](https://github.com/sandboxie-plus/Sandboxie/pull/5804) (thanks 0x391F)

- added the sources of Wineboxie, a manager for Wine prefixes on Linux, to the source tree
  - Note: the Linux products have their own version numbers and changelog, see SandboxieLinux/CHANGELOG.md
- added an offline documentation browser with search, bookmarks, localized help and contextual F1 and hover previews
- added a one-time warning before enabling direct INI editing in Sandbox Options and Global Settings

### Added
- added `JunctionPath=source,target` to redirect accesses from a virtual source path to a real target path (DOS and NT path forms, including drive roots), with `JunctionBlockRawAccess=[y|n]` as a best-effort user-mode compatibility option to deny direct access to the target; note that this option is not a security boundary and can be bypassed, real blocking would require driver support

### Changed
- reworked SandMan into a backend-agnostic architecture so its logic can be reused by a future Linux version: the shared code was moved out of QSbieAPI.dll into a new QBoxAPI.dll, and MiscHelpers.dll was split into CoreHelpers.dll and GuiHelpers.dll
- Sandboxie-Plus can now also be built with CMake
- MiscHelpers.dll was split into CoreHelpers.dll and GuiHelpers.dll, and the code shared by both products was moved out of QSbieAPI.dll into QBoxAPI.dll
- cross-boundary handle-duplication broker (API_DUPLICATE_OBJECT) is now disabled by default 
  - it has no known use in normal operation and widens the sandbox boundary; a box that needs it must set 'AllowCrossBoundaryHandleDuplication=y', and blocked attempts are logged as SBIE2340 (naming the program) so it can be allowed for a specific peer via OpenIpcPath=$:ProcessName.exe or AllowUnnamedSectionDuplication=y
- improved INI syntax highlighting and added an option to hide INI tooltips while following documentation

### Fixed
- fixed commands sent to SandMan during startup being lost before connection [#5808](https://github.com/sandboxie-plus/Sandboxie/pull/5808)
- fixed add-on installation status, refresh and download error handling [#5596](https://github.com/sandboxie-plus/Sandboxie/pull/5596)
- fixed incorrect SandMan security warnings for `StripSystemPrivileges` [#5805](https://github.com/sandboxie-plus/Sandboxie/pull/5805) (thanks ilesssh)
- fixed line numbers disappearing when returning to the global INI section editor
- fixed SandMan opening windows on the wrong monitor after a display was disconnected, overwriting saved monitor preferences, and repositioning already visible windows
- fixed SBIE log messages being randomly truncated when a log entry wrapped around the end of the driver's message ring buffer (API_GET_MESSAGE copied the payload with a non-wrap-aware memcpy)
- fixed a possible out-of-bounds write and empty/garbage short-name copies when creating files in a sandbox whose root is on an SMB/network share: the short-name directory query result was used without verifying a record was actually returned (an SMB share can report success with no data) and without bounding the short-name length (thanks AcidGreg)
- fixed a sandbox file copy being left locked (sharing violation for other processes until the owner exits) when file creation failed during post-processing: the copy handle is now released on every failure/exception path (thanks AcidGreg)
- fixed INI saves silently discarding pending form edits and Sandbox Options accepting failed INI writes
- fixed separated user folders missing from directory listings in privacy mode or with write-only access rules
- fixed a SandMan crash when choosing Quit in the certificate reminder while Global Settings was open
- fixed installer URLs being split across lines in the generated WinGet manifest [#5795](https://github.com/sandboxie-plus/Sandboxie/pull/5795) (thanks isaak654)
- fixed the INI syntax help for `AllowAiAgent` to show the correct default of `y` [#5815](https://github.com/sandboxie-plus/Sandboxie/pull/5815) (thanks supremeLarping)
- fixed SandMan deleting valid shortcuts at the root of the Start Menu during synchronization [#5821](https://github.com/sandboxie-plus/Sandboxie/pull/5821) (thanks xfqwdsj)
- fixed SBIE1231 (A4) omitting the process name and reporting the same status for path initialization failures, missing Windows Filtering Platform entries and denied read access to the executable [#5810](https://github.com/sandboxie-plus/Sandboxie/pull/5810) (thanks mihomoQ)
- fixed intermittent SBIE2205 ConsoleInit errors when launching multiple console applications simultaneously in the same sandbox [#5807](https://github.com/sandboxie-plus/Sandboxie/pull/5807) (thanks mihomoQ)

### Removed
- removed support for building Sandboxie-Plus with Qt 5



## [1.19.2 / 5.74.2] - 2026-12-14

### Added
- added `IfParent`/`SkipParent` and `ParentSameName=y|n` executable-name conditions for `CustomProcessCommandLine` [#5766](https://github.com/sandboxie-plus/Sandboxie/pull/5766)
- added a `DisableMitigationClearing=y` global setting as a fallback to stop the driver from relaxing a boxed process' mitigations (dynamic-code / CFG / signature level); off by default, so normal sandboxing (primary-token replacement) is unaffected
- added auto-scroll controls with pause/resume for Sbie Messages, Recovery Log, Notifications, and File Recovery
- added the "Pause task list refresh during interaction" option to pause refreshes while menus are open or the list is being scrolled [#5788](https://github.com/sandboxie-plus/Sandboxie/pull/5788)
- added warnings for programs enabled as both Leader and Lingering, with contextual Stop Behaviour help [#5788](https://github.com/sandboxie-plus/Sandboxie/pull/5788)
- added confirmation before changing sandbox data locations, warning that existing content is not moved automatically [#5788](https://github.com/sandboxie-plus/Sandboxie/pull/5788)
- added a compatibility template for MacType [#5755](https://github.com/sandboxie-plus/Sandboxie/pull/5755)

### Changed
- made log auto-scroll resume indicators compact, with labels shown on hover or keyboard focus; set `Options/CompactAutoScrollButton=false` to keep labels visible
- improved imbox handling with new hardened code from Major Privacy
- refreshed sandbox Start Menu entries asynchronously when hovering over Run to prevent stale entries [#3277](https://github.com/sandboxie-plus/Sandboxie/issues/3277) [#5788](https://github.com/sandboxie-plus/Sandboxie/pull/5788)
- merged Leader and Lingering program lists in Stop Behaviour, with inline type editing and shared template visibility [#5773](https://github.com/sandboxie-plus/Sandboxie/issues/5773) [#5788](https://github.com/sandboxie-plus/Sandboxie/pull/5788)

### Fixed
- fixed incorrect pending-change highlighting and Apply behavior for AI Integration settings
- fixed INI editor correction suggestions for case-insensitive subsequence matches
- fixed translation extraction for conditional MCP messages across build configurations [#5762](https://github.com/sandboxie-plus/Sandboxie/pull/5762)
- fixed `CustomProcessCommandLine` argument edge cases and improved failure handling and SandMan command-line refresh [#5766](https://github.com/sandboxie-plus/Sandboxie/pull/5766)
- fixed repeated loading and unloading of SbieDll leaking resources and eventually closing the calling application [#5770](https://github.com/sandboxie-plus/Sandboxie/issues/5770) [#5771](https://github.com/sandboxie-plus/Sandboxie/pull/5771)
- improved Chromium-based application detection for renamed ELF DLLs and avoided unrelated DLL matches [#5749](https://github.com/sandboxie-plus/Sandboxie/issues/5749) [#5756](https://github.com/sandboxie-plus/Sandboxie/pull/5756)
- fixed SBIE1242 monitor overflow when trace messages for very long paths were truncated [#5761](https://github.com/sandboxie-plus/Sandboxie/pull/5761)
- fixed DLL loading failures after accessing very long file names [#5754](https://github.com/sandboxie-plus/Sandboxie/issues/5754) [#5760](https://github.com/sandboxie-plus/Sandboxie/pull/5760)
- fixed process-list filter expansion to reveal matches temporarily and restore the previous tree state
- fixed boxed `msiserver` terminating prematurely with Error 1069 when started explicitly before any client loads `msi.dll` [#5780](https://github.com/sandboxie-plus/Sandboxie/pull/5780)
- fixed sandboxed Windows services whose runtime checks for `services.exe` as parent process (such as Go, .NET, and Topshelf services) failing to start with Error 1069; configurable via `FakeServiceParent` [#3795](https://github.com/sandboxie-plus/Sandboxie/issues/3795) [#4095](https://github.com/sandboxie-plus/Sandboxie/issues/4095) [#4164](https://github.com/sandboxie-plus/Sandboxie/issues/4164) [#5779](https://github.com/sandboxie-plus/Sandboxie/pull/5779)
- fixed outdated dynamic driver offsets for Windows 11 24H2 / Server 2025 (build 26040+) on x64 and ARM64, so the best-effort process-mitigation relaxation targets the correct `EPROCESS` SignatureLevel/MitigationFlags fields instead of stale ones; also raised the latest-known Windows 11 build to 29704 [#5781](https://github.com/sandboxie-plus/Sandboxie/issues/5781)
- improved SandMan responsiveness by scanning sandbox Start Menu shortcuts asynchronously after the last process exits [#5788](https://github.com/sandboxie-plus/Sandboxie/pull/5788)
- fixed CNG Key Isolation and other non-SAMR interfaces failing inside a box (e.g. `NCryptOpenStorageProvider` returning `RPC_X_BAD_STUB_DATA` unless `OpenSamEndpoint=y`): the SAM procedure-number filter on lsass' `\RPC Control\samss lpc` endpoint no longer misfires on those interfaces, whose procedure numbers (such as Key Isolation's 2 and 10) collided with blocked SAMR operations; SAMR itself stays filtered [#5727](https://github.com/sandboxie-plus/Sandboxie/issues/5727) [#5744](https://github.com/sandboxie-plus/Sandboxie/pull/5744)
- fixed a Driver Verifier stop (DDI compliance, `0xC4`/`IrqlZwPassive`) at every sandboxed process start: `Process_IsInAppPkg` now queries the app package before `Process_Create` acquires `Process_ListLock` at `APC_LEVEL`, instead of making `Zw*` calls while the lock is held [#5741](https://github.com/sandboxie-plus/Sandboxie/pull/5741)
- fixed SandboxieRpcSs killing a program started in the box after its linger check: when only lingering processes remained it called `SbieDll_KillAll`, which also terminated a program started in the box after the check (e.g. every second back-to-back `Start.exe /wait` run, killed with `DBG_TERMINATE_PROCESS` `0x40010004`); it now kills only the processes the check found with `SbieDll_KillOne` [#5742](https://github.com/sandboxie-plus/Sandboxie/pull/5742)
- fixed a binding-handle memory leak in the EpMapper service: each binding returned by `RpcMgmtEpEltInqNextW` is now freed with `RpcBindingFree`, so SbieSvc no longer leaks memory on every endpoint lookup from a sandboxed process [#5706](https://github.com/sandboxie-plus/Sandboxie/issues/5706) [#5743](https://github.com/sandboxie-plus/Sandboxie/pull/5743)
- fixed AF_UNIX connections to sockets created inside the same sandbox [#5789](https://github.com/sandboxie-plus/Sandboxie/issues/5789) [#5790](https://github.com/sandboxie-plus/Sandboxie/pull/5790) [#5791](https://github.com/sandboxie-plus/Sandboxie/pull/5791)



## [1.19.1 / 5.74.1] - 2026-11-21

### Added
- added line numbers to the built-in INI section editors, with an Advanced Editor Settings toggle and Ctrl+G destination highlighting; copying and saving exclude the line numbers
- added per-dialog GUID name controls to Rename Sandbox and the New Box wizard, with alias overwrite confirmation; GUID-like names offer regeneration without being copied into aliases, and the global GUID option only supplies the wizard default
- added batch sandbox name and alias editing with Previous/Next draft navigation; OK saves and advances, the final OK saves remaining drafts, and Cancel warns before discarding unsaved edits
- added configurable sandbox border labels on all four window edges through `BorderLabelPosition`, with adjustable position, stacked or rotated side text, fixed/adaptive placement, and a dedicated Box Border tab in sandbox options
- added customizable sandbox border label fonts with native style and writing-system selection, GDI preview, synchronized point size, immediate font-only Apply, and reset to legacy defaults
- added `CustomProcessCommandLine` to conditionally add, remove, replace, or clear sandboxed process arguments
- added opt-in, per-process `FakeProcessMitigations` compatibility reporting for dynamic-code and extension-point restrictions without changing actual Windows mitigation enforcement
- added an opt-in MCP server to SandMan, so an AI agent can help troubleshoot a sandbox: it is started from the new "Troubleshoot with an AI Agent" toolbar button, listens on a local named pipe only, and stays off until it is explicitly enabled
- added `SbieMcp.exe`, a stdio bridge that connects any MCP capable AI client to a running SandMan
- added a pairing step the agent must pass before any tool works: it has to repeat a one time code shown in SandMan, sandboxed callers are rejected on the driver's verdict rather than by image name, and the pairing code is never written to the audit log
- added an audit trail and a consent prompt for every change an agent wants to make: configuration edits are shown as a verbatim diff and commands to run are shown verbatim, each confirmed by the user per call; there are no tools to delete a box or its contents and no way for an agent to start a program elevated
- added the AI Agent Session window, listing everything the agent asked for and everything the user answered, with "Finish" to end a session and submit, "Cancel" to abort it, and a three way close that asks whether the MCP server should keep running
- added an issue report submission window for AI agent sessions, carrying the agent's write-up, a separate log of the actions actually taken, optional Sandboxie.ini and trace log attachments with a tooltip spelling out what will and will not be included, and a success/failure choice for the case where the agent never established the outcome; nothing is ever sent without the user pressing "Send Report"
- the agent is instructed to keep its write-up current as it works, so closing the console at any point still leaves something worth submitting

### Changed
- switched x64 build to qt 6.8.4
- changed pending-change tracking to support individually applied numeric fields without clearing unrelated pending highlights

### Fixed
- fixed misleading comment highlighting for INI lines starting with `;` without `=`; saving now shows a line-numbered error recommending `#` and preserves unsaved edits [#5685](https://github.com/sandboxie-plus/Sandboxie/issues/5685)
- fixed numeric fields retaining their pending-change highlight after keyboard editing and clicking Apply in sandbox options and global settings
- Language corrupted after version 1.16.0 [#5079](https://github.com/sandboxie-plus/Sandboxie/issues/5079)
- fixed immediate portable sandbox configuration updates reporting success when saving the INI file or reloading the configuration fails
- fixed boxed processes not terminating when closing the SandMan window with termination-on-exit enabled, and prevented premature termination when canceling portable cleanup [#5696](https://github.com/sandboxie-plus/Sandboxie/issues/5696)
- fixed sandbox options not showing the default sandbox icon on opening when no custom icon is configured
- fixed windows 7 incomatibility introduced in 1.19.0
- fixed submitting an issue report leaving an async progress operation registered for ever, which made the next modal wait - "Saving TraceLog..." for instance - hang; the upload is now registered only once it is actually running
- fixed concurrent process creations serializing on the global configuration lock, caused by the force-rule scan enumerating every `Templates.ini` section and the configuration use count being adjusted under an exclusive lock
- fixed the Local Templates list not populating on first visit [#5715](https://github.com/sandboxie-plus/Sandboxie/issues/5715/)
- fixed empty or stale App Compatibility lists; added prelisting, scan status and manual checking [#5718](https://github.com/sandboxie-plus/Sandboxie/issues/5718)
- fixed severe slowdowns (e.g. FPS drops in games) in sandboxed applications that often call `GetUserDefaultUILanguage`, `LoadString`, `FindResource` or `FormatMessage`: the temporary impersonation around each system call reset ntdll's cached UI language settings, so every lookup re-read them from the registry [#5628](https://github.com/sandboxie-plus/Sandboxie/pull/5628)
- fixed reversed Yes/No handling when enabling a disabled or user-restricted sandbox
- fixed issues with new Administrator protection [#5703](https://github.com/sandboxie-plus/Sandboxie/issues/5703)
- Fix heap corruption on the box border thread [#5722](https://github.com/sandboxie-plus/Sandboxie/pull/5722)
- Fix process creations serializing on the configuration lock [#5728](https://github.com/sandboxie-plus/Sandboxie/pull/5728)
- Fix main image path letter case mismatch with the launch command line [#5729](https://github.com/sandboxie-plus/Sandboxie/pull/5729)
- fixed SandMan crashing on exit (often after a ~30 second hang) when a box script was blocked on a call into the UI: stopping the script engine no longer deadlocks and its pending calls are cancelled instead of being left behind by a terminated thread
- fixed SandMan crashing at startup when foreign code injected into the process touched Qt before the main thread, making Qt 6.8 treat the wrong thread as the main thread; MiscHelpers no longer creates a QObject during DLL initialization
- fixed SandMan crashing when finishing the New Box wizard if the box list was not refreshed after creating the box, `CreateBox` now always reloads the box list
- fixed an uncaught `bad_alloc` when a foreign window reported an absurd title length while SandMan enumerated windows
- fixed SandMan crashing when the script engine could not allocate its stacks (low memory or third-party software blocking it); the script now fails with an error instead
- fixed a crash in the Run Sandboxed dialog when it was closed while one of its nested dialogs was open
- fixed the message log view growing without limit, which could exhaust memory in long sessions
- fixed `~CSbieObject` dereferencing `theAPI` after it was released during shutdown
- fixed a crash when dragging a box to a position past the end of its group in the box view
- fixed a crash when an issue report upload finished after its dialog had been closed
- fixed a crash when a process event arrived for a process whose box had been removed from the configuration, removed boxes now also drop their processes from the global process list
- fixed a crash in the Options and Global Settings windows when a deferred layout update ran after the window was closed
- fixed a crash on exit with the Troubleshooting Wizard open, its shadow boxes are now discarded while the API is still available
- worked around a Qt 6.8 crash when activating a window while a modal dialog without a native window was shown
- fixed SBIE2218 `[86 / 00000005]` and a hanging requester when elevating a program in a box with Windows Administrator Protection enabled



## [1.19.0 / 5.74.0] - 2026-10-23

### Fixed
- fixed kernel pool out-of-bounds write in `Api_CopyStringFromUser`, which placed the terminator one character past its allocation and copied two bytes beyond the caller's string (reached through `API_UPDATE_CONF`)
- fixed `Session_ListLock` and the raised IRQL being leaked for the lifetime of the driver when the monitor put handlers faulted on a user mode string
- fixed `API_MONITOR_GET_EX` copying eight bytes of the log buffer past each entry, and its bounds check being defeated by a USHORT cast and a signed underflow
- fixed kernel stack buffer overflow in `_wntoi` when a box's `NetworkAccess` rule carried a long port token
- fixed `BlockLocalLoop` never blocking IPv4 loopback, because `WFP_isLoopback` tested the last octet of the address instead of the first
- fixed kernel pool over-read in the rename/link minifilter path, where `FileNameLength` out of the caller's information buffer was used as a length without being checked against that buffer
- fixed the new LPC implementation leaking the per-connection port handle and any pending reassembly buffer on every disconnect
- fixed concurrent requests on one LPC connection racing the shared reassembly state, which could free it twice
- fixed stack buffer overflow in `MSGID_SBIE_INI_SET_DAT`, where the unterminated `setting` field was appended to a fixed size path buffer
- fixed `SbieIniServer` abandoning its critical section when a handler faulted, which left every later INI request blocked on it
- fixed `value_len` being truncated while scaled to bytes in the INI setting and template handlers, so a large value passed the bounds check and was then read far past the message
- fixed `GUI_MAP_WINDOW_POINTS` copying more points out of a request than it actually carried, returning service heap to the caller
- fixed `WndHookRegisterSlave` returning while holding `m_SlavesLock` on two caller reachable rejections, which wedged the GUI proxy for the rest of the session
- fixed `GUI_GET_RAW_INPUT_DEVICE_INFO` truncating its size while scaling it to bytes, so an over large `cbSize` skipped both bounds checks and was handed to the OS as a buffer size
- fixed the desktop `startExplorer` and `startRun` actions launching as LocalSystem rather than with the calling user's token
- fixed `PORT_DATA_INFO` being read without requiring the whole structure to lie inside the LPC message
- fixed the ALPC connect reply returning its uninitialised tail - up to `PIPE_MAX_DATA_LEN` of service heap - to the caller
- fixed global ("asterisk") queue names having no session scoping, which let any unsandboxed process squat a well-known name such as the interactive queue
- fixed the UAC packet being accepted with no minimum length, and its string offsets being used without being checked against it
- fixed the ICMP echo reply fix-up writing a whole `ICMP_ECHO_REPLY` past a caller sized reply buffer when the echo itself failed
- fixed `request_size` not being checked against the message in the ICMP echo handler, which put up to 64 KB of service heap on the wire
- fixed `m_WorkersList` being mutated without taking the lock that exists for it, so concurrent startup requests could close and free the same worker twice
- fixed `UserServer::OpenFile` using unvalidated request offsets, and matching the box's file rules against a path that was not canonical
- fixed a WCHAR/byte length confusion in the SbieDrv `API_GET_FILE_NAME` handler that over-read the file-object name into the caller's buffer
- fixed two paged-pool leaks in the SbieDrv `API_RENAME_FILE` handler (an early return and a faulting user copy) reachable by a sandboxed process
- fixed the SbieDrv `API_OPEN_FILE` handler not checking its allocation and leaking it when the user copy faulted
- fixed the spooler ALPC message filter being dead code on Windows 8.1+ (the driver compared the port id against the wrong literal, so the filter never armed)
- fixed a kernel NULL-pointer dereference and a NonPagedPool leak in the `NetworkAccess` firewall-rule parser (`netfw.c`)
- fixed a wrong range-overlap test in the firewall-rule parser that could insert overlapping ranges and make a Block rule stop matching
- fixed two paged-pool leaks on the error paths of the driver configuration variable expander (`Conf_Expand_2`)
- fixed the SbieDrv `API_IS_BOX_ENABLED` handler dereferencing an unprobed user SID pointer in kernel mode
- fixed `proc->file_lock` and the raised IRQL being leaked if `WFP_UpdateProcess` faulted in the SbieDrv `API_REFRESH_FILE_PATH_LIST` handler
- fixed a use-after-free of a protected-root list entry in the file minifilter (the node was read after its lock was released)
- fixed `proc->threads_lock` being leaked if the output write faulted in the `itok`/`ttok` paths of the SbieDrv process-query handler
- fixed the duplicated-handle access re-validation being skipped for Directory/SymbolicLink/Job objects in `Syscall_DuplicateHandle_3` (a loop counter clobbered the type length before the suffix test)
- fixed the SbieDrv `API_OPEN_PROCESS` handler dereferencing the terminated-process sentinel with a lock held when asked for PID 0
- fixed two token references and a handle being leaked if the output write faulted in the SbieDrv `API_FILTER_TOKEN` handler
- fixed a 32-bit truncation of the entry size in the driver monitor-log writer that could overflow the log buffer
- fixed SandMan over-reading an unterminated file path out of a queue reply (`MAN_FILE_MIGRATION`), which a sandboxed process could use to crash the UI
- fixed INI section names not being rejected for CR/LF or brackets, which let a caller forge additional sections/settings and bypass a per-section `EditAdminOnly` lock
- fixed the SbieSvc `USER_SHELL_EXEC` handler using an unvalidated, possibly-unterminated wire path offset
- fixed the SbieSvc `MSGID_SBIE_INI_SET_DAT` handler using an unvalidated `value_len` as the write length, reading past the request buffer
- fixed the INI setting handlers not terminating their fixed-size `section`/`setting`/`password` wire fields before use
- fixed a per-message heap leak in the SbieSvc log drain loop (`DriverAssist::LogMessage`)
- fixed `GUI_CHANGE_DISPLAY_SETTINGS` passing an unterminated device name and an unbounded DEVMODE to the display API
- fixed `GUI_GRANT_HANDLE` leaking the two bitmaps `GetIconInfo` creates on every call
- fixed `GUI_GET_WINDOW_PROP` and `GUI_FIND_WINDOW` treating a caller-chosen value outside the atom range as a raw string pointer
- fixed `GUI_SET_CLIPBOARD_DATA` not validating the request length and not bounding the caller-supplied data length
- fixed the SbieSvc process-info handler disclosing any process's command line/image path to any local user (now restricted to the caller's session or administrators)
- fixed the SbieSvc WOW64 registry-open handler indexing a fixed prefix of `KeyPath` without checking its length or termination
- fixed the SbieSvc named-pipe read handler returning the uninitialised tail of its reply buffer (information disclosure)
- fixed the SbieSvc terminal `GetName` handler leaking uninitialised stack into its reply and terminating the wrong buffer
- fixed the four SbieSvc terminal query handlers having no caller gate and taking a session id off the wire, letting any user query other sessions as SYSTEM; `QUERY_INFO` now also allow-lists the information class
- fixed the SbieSvc ImBox `QueryHandler` leaking its critical section (and deadlocking the mount subsystem) when the queried mount raced to NULL
- fixed the SbieSvc queue server accepting an unbounded number of undrained requests (per-queue cap added)



## [1.18.8 / 5.73.8] - 2026-10-17

### Added
- made it easier to choose a sandbox in Set Open and Set Force dialog: select from a list showing sandbox names and aliases, or start typing a name or alias to see suggestions
- added an option to skip the Set Open and Set Force dialog when only one sandbox is available. Check "Skip this dialog when only one sandbox is enabled" to use that sandbox automatically. The dialog is shown by default [#5653](https://github.com/sandboxie-plus/Sandboxie/issues/5653)
- added "fixboxdacls" command to KmdUtil.exe, it adds the AppContainer ACEs to already existing boxes
- added `KeepBroadGroupsInAppContainerToken=n` to restore the old all-deny-only AppContainer stand-in token
- added `NeutralizeLowBoxToken=n` to let a direct `NtCreateLowBoxToken` call through
- `FakeAppContainerToken` is now evaluated, `=n` lets a boxed program create real AppContainer children

### Fixed
- fixed video playback in sandboxed Firefox on sites awaiting `mediaCapabilities.decodingInfo()`, like espn.com
- fixed boxes lacking AppContainer ACEs, which made an AppContainer child of a boxed program die with `0xC0000022`
- fixed the restricted stand-in for an AppContainer token disabling every group, leaving it unable to open `\KnownDlls`
- fixed boxed IPC objects lacking AppContainer ACEs, which crashed Firefox's media CDM process in app compartment boxes as it could not connect to the boxed epmapper
- fixed "SBIE2204 Cannot start sandboxed service RpcSs (1341)" from AppContainer processes in app compartment boxes, they now find the already running boxed RpcSs
- fixed an out-of-bounds read in the GUI proxy's MapWindowPoints handler leaking service heap to sandboxed callers
- `UnRestrictAppContainerToken` no longer defaults to on for MS Edge, the stand-in token works for it again
- fixed Import Boxes not letting the user choose where the imported sandboxes are created [#5657](https://github.com/sandboxie-plus/Sandboxie/issues/5657)



## [1.18.7 / 5.73.7] - 2026-10-16

### Fixed
- FIXED SECURITY ISSUE ID-43: kernel pool and stack buffer overflow via the SbieSvc ImBox mount handlers and the SbieDrv `API_PROTECT_ROOT` / `API_UNPROTECT_ROOT` handlers (GHSA-mvcr-mmcq-27xq)
  - `File_Api_ProtectRoot` and `File_Api_UnprotectRoot` took the length of the caller supplied `reg_root` with an unbounded `wcslen` and copied it into fixed `WCHAR[MAX_REG_ROOT_LEN]` destinations - a pool allocation sized only for the trailing `file_root` in the first case and a kernel stack buffer in the second - without probing the user pointer at all
  - `MSGID_IMBOX_MOUNT` / `MSGID_IMBOX_UNMOUNT` never checked that the fixed `reg_root[MAX_REG_ROOT_LEN]` wire field was NUL terminated before handing it to the driver, so string processing continued into the `file_root` field that follows it; since the service's request buffer is terminated at exactly the caller declared `h.length`, an unprivileged non-sandboxed process chose both the overflow length and every byte of its content (the `MSGID_IMBOX` handlers reject only *sandboxed* callers, and the service port has a NULL DACL by design)
  - both driver handlers now capture the name through a bounded, probing, single-fetch helper that rejects a `reg_root` which is not terminated within `MAX_REG_ROOT_LEN` characters instead of truncating it, validate `file_root` against a bounded maximum, and release their allocation rather than leak it if the copy faults; `File_Api_ProtectRoot` also reports `STATUS_INSUFFICIENT_RESOURCES` instead of claiming success when the root could not be allocated, which previously left the service believing a root was protected when it was not
  - the ImBox request handlers now validate every caller supplied string before first use, including the root lookup, which also closes a heap overflow in `MSGID_IMBOX_ENUM` whose reply was sized on the assumption that every stored root name fits `MAX_REG_ROOT_LEN`; that reply is now sized from the stored names themselves
  - fixed `MSGID_IMBOX_CREATE` constructing a `std::wstring` from an invalid iterator range when the requested `file_root` contained no path separator, which crashed the service on an unprivileged request
- FIXED SECURITY ISSUE ID-44: sandbox escape via the SbieDrv `API_SET_LOW_LABEL_KEY` handler (found by internal audit)
  - `Key_Api_SetLowLabel` checked containment with `Box_IsBoxedPath(proc->box, file, ...)`, which compares a `\REGISTRY\...` name against the box's *file* path and therefore never matches, and the sense was inverted on top of that, leaving the deny branch unreachable; as the key is then opened with `KEY_ALL_ACCESS | WRITE_DAC` from kernel mode (no DACL check) and given `Driver_LowLabelSd`, any sandboxed process could make any registry key on the system world-writable - it now uses the `key` component with the correct sense, matching `key.c:437`
- FIXED SECURITY ISSUE ID-45: arbitrary kernel write via the SbieDrv `API_MONITOR_GET2` handler (found by internal audit)
  - `Session_Api_MonitorGet2` bounded entries with `entry_size > buffer_len - sizeof(LOG_BUFFER_SIZE_T)`, which underflows for a `buffer_len` below 4, and `ProbeForWrite` does nothing at all for a zero length so `buffer_ptr` was never validated either, letting a caller that passes `buffer_len = 0` have the monitor log written to an arbitrary address; it now rejects a buffer too small for the terminating null length and reserves room for that terminator using a 64-bit addition (`Session_Api_MonitorGetEx` has a related underflow that is not yet addressed)
- FIXED SECURITY ISSUE ID-46: kernel pool overflow parsing `Certificate.dat` (found by internal audit)
  - `b64_decoded_size` subtracted a byte for every trailing `=` with no cap while `b64_decode` writes 3 bytes per 4-character group, so a SIGNATURE line ending in a long run of `=` got an allocation far smaller than the decode writes - with enough padding it reached zero and then underflowed; `KphValidateCertificate` decodes before verifying anything and `MSGID_SBIE_INI_SET_DAT` lets a non-admin have the service write `Certificate.dat`, so this needed no elevation - the size now rejects a non-multiple-of-4 length and clamps the padding to 2, `b64_decode` bounds every store against `outlen`, and the caller checks its result
- FIXED SECURITY ISSUE ID-47: sandboxed process obtained a write handle to a host directory via the SbieDrv `API_RENAME_FILE` handler (found by internal audit)
  - `File_Api_Rename` opened the rename target's parent directory for `FILE_GENERIC_WRITE` without `OBJ_KERNEL_HANDLE`, so the handle landed in the *calling* sandboxed process's handle table, and with `PreviousMode == KernelMode` and no `OBJ_FORCE_ACCESS_CHECK` it carried write access the box has no rights to; it now sets `OBJ_KERNEL_HANDLE` and closes with `ZwClose` - the DACL is still deliberately not checked, since that is how this API grants the access box policy allows
- FIXED SECURITY ISSUE ID-48: stack buffer overflow in the SbieSvc GUI proxy via `GUI_GET_CLIPBOARD_FORMATS` (found by internal audit)
  - `GetClipboardFormats` appended one `ULONG` per stored clipboard format into the 32 KB stack reply buffer shared by all slave handlers with no bound, and the count is caller driven because `SetClipboardDataSlave` stores any `req->format` with no cap and `GUI_EMPTY_CLIPBOARD` is parent-only, so a sandboxed process could smash the LocalSystem slave thread's stack; the loop is now bounded by `MAX_RPL_BUF_SIZE` (moved to `GuiServer.h`) as `EnumWindowsSlave` already was, and a box may no longer store an unbounded number of distinct formats
- FIXED SECURITY ISSUE ID-49: heap buffer overflow in SbieSvc via `MSGID_SBIE_INI_TEMPLATE` (found by internal audit)
  - `SbieIniServer::SetTemplate` never terminated the fixed `varname[66]` wire field on the `req->user == 0` path before `wcscpy`ing it into the `setting[66]` field of a roughly 288 byte heap block, and a request buffer is only terminated at the caller declared `h.length`, so the copy ran on to the end of the message with a length and content of the caller's choosing; both `varname` and `password` are now terminated right after the length check, as in `namedpipeserver.cpp`



## [1.18.6 / 5.73.6] - 2026-10-11

### Added
- added Persian (Farsi) translations for SandMan, the Troubleshooting Wizard and the installer [#5633](https://github.com/sandboxie-plus/Sandboxie/pull/5633) (thanks imalyzer)

### Fixed
- fixed corrupted SBIE message links in SandMan when URL-encoded characters were interpreted as message placeholders
- FIXED SECURITY ISSUE ID-40: local privilege escalation from standard user to SYSTEM via the SbieSvc updater service (reported by ghostx86)
  - the MSGID_PROCESS_RUN_UPDATER `elevate=2` path starts UpdUtil.exe with the service's SYSTEM token and is reachable by passing a caller-image signature check that can be satisfied by injecting code into any signed Sandboxie process; this remains available to non-administrative users (no UAC prompt), but UpdUtil is now safe to run as SYSTEM with attacker-chosen arguments:
    - when running under the SYSTEM account UpdUtil now only accepts the signature-gated update/add-on management actions (update, upgrade, install, modify) and refuses the raw file utility actions (download, print, run_setup, get_cert), which otherwise wrote caller-controlled content to caller-controlled paths
    - add-on removal read the `UninstallString` to execute from any hive; it is now read only from the admin-writable HKLM hive, so a standard user can no longer plant the command via HKCU
    - the `/restart` and `/open:` steps launched `KmdUtil.exe` / `start.exe` from the caller-supplied `/path:` directory; they now run from UpdUtil's own (admin-only) install directory
  - hardened `IsCallerSigned` to read the caller's image path from the kernel (`QueryFullProcessImageName`) instead of the spoofable process PEB
- FIXED SECURITY ISSUE ID-41: sandbox isolation bypass via the SbieDrv `API_PROCESS_EXEMPTION_CONTROL` driver handler (GHSA-vwqp-f692-7jxq)
  - the caller signature check in `Api_ProcessExemptionControl` only recorded `STATUS_ACCESS_DENIED` into a local variable and fell through, so an unsigned local process could still set another sandboxed process's `AllowInternetAccess` / `ipc_allowSpoolerPrintToFile` flags - overriding network blocking (`wfp.c`) and spooler print-to-file interception (`file_flt.c`) - before the handler returned the (cosmetic) denial; it now aborts immediately on a failed signature check, matching `Api_SetSecureParam`
- FIXED SECURITY ISSUE ID-42: path-traversal sandbox escape via the SbieSvc `MSGID_FILE_SET_ATTRIBUTES` / `MSGID_FILE_SET_SHORT_NAME` handlers (GHSA-524m-vh66-wmxw)
  - `CheckBoxFilePath` / `CheckBoxKeyPath` validated the sandbox prefix with a case-insensitive compare only and never rejected `..` components, so a sandboxed process could send a path that string-prefixed its box directory but resolved (via `..`) to a host file, letting the SYSTEM service change the timestamps/attributes or 8.3 short name of arbitrary host files; both functions now reject any `..` path component
- fixed local kernel NULL-pointer dereference in the SbieDrv `API_UNLOAD_DRIVER` handler (GHSA-pjhp-45j7-4rp2)



## [1.18.5 / 5.73.5] - 2026-09-25

### Fixed
- fixed Chromium-based browsers and Electron applications crashing in Application Compartment boxes due to incorrect hook target detection [#5609](https://github.com/sandboxie-plus/Sandboxie/issues/5609)
- fixed FileID queried through fsutil is not inverted like normal [#5612](https://github.com/sandboxie-plus/Sandboxie/issues/5612)



## [1.18.4 / 5.73.4] - 2026-09-06

### Added
- added low-noise `SbieTrace` logging for `Shell_NotifyIconW` calls, including the message, icon identity (`NIF_GUID`/GUID or `HWND`/`uID`), and effective direct/proxy route
- added the `Show Future Settings` editor setting (enabled by default) to include future-version settings in SandMan INI completion candidates

### Changed
- changed `UseShellNotifyIconProxy` to remain enabled by default for `OpenWinClass=*` while allowing explicit use for other sandboxed processes; non-`OpenWinClass=*` cases default to direct routing
- improved SandMan INI editor auto-completion with synchronized per-editor metadata, context-aware semantic ranking, fuzzy matching, and deferred refreshes during rapid typing or deletion
- improved INI completion-popup tooltips jumping between sides or overlapping candidates when displaying large setting descriptions

### Fixed
- fixed stale INI completion-popup candidate tooltips during editing and limited `Template`/`TemplateReject` tooltips to setting-name text
- fixed SandMan File Panel "Create Shortcut" producing a shortcut without a working directory, so the sandboxed program inherited SandMan's current directory and applications that open their data files by relative path failed to find them [#5542](https://github.com/sandboxie-plus/Sandboxie/issues/5542)
- fixed wrong return type in SbieSvc
- fixed archive path cleaning

### Removed
- removed 'ExposeBoxedSystem=y' option



## [1.18.3 / 5.73.3] - 2026-08-30

### Added
- added a visible `Cleanup Trace Log` action to the standalone SandMan trace monitor

### Fixed
- fixed File Migration action dropdown changes being discarded when clicking Apply or OK while the editor still has focus [#5548](https://github.com/sandboxie-plus/Sandboxie/issues/5548)
- fixed SandMan File Panel and Browse Files preserving expanded folders and restoring selection, keyboard focus, and scrolling to the nearest surviving item after deletion [#5499](https://github.com/sandboxie-plus/Sandboxie/issues/5499)
- fixed Start.exe autorun handling for oversized registry values, bounded shortcut paths, paginated Startup directories, and dynamically sized launch command lines
- fixed SandMan Trace Log crashes and stale entries when clearing the log while integrated and standalone trace views are open
- fixed standalone Trace Logging controls not reflecting the monitor state or disabling logging after the monitor window was closed; closing now offers stop-and-clear, disable-while-retaining logs, or continued logging
- fixed a Firefox 154 MFCDM AppContainer launch failure in Standard Isolation (SBIE2112; DLL/driver pipe-name mismatch) [#5549](https://github.com/sandboxie-plus/Sandboxie/issues/5549)
- fixed a box initialisation issue for processes with an AppContainer token



## [1.18.2 / 5.73.2] - 2026-08-16

### Added
- added outside sandboxed-window border modes (`onoutside`, `ttloutside`, and `alloutside`) in SandMan; these draw the configured border outside the application frame, while the new `BorderInsideMaximized=y` setting (enabled by default) moves the border and label inside maximized or snapped windows so they remain visible
- added persistence for manually expanded and collapsed SandMan process-tree branches across task-list refreshes and UI restarts [#5491](https://github.com/sandboxie-plus/Sandboxie/pull/5491)
- added global `BoxAliasDisplayMode` controls for display-only sandbox names across SandMan, Start.exe, window titles, borders, tooltips, recovery logs, and messages, while preserving the real box name for paths and operations; Import Sandboxes can optionally read archived aliases [#5521](https://github.com/sandboxie-plus/Sandboxie/issues/5521)
- added an optional literal search box to compact and non-compact SandMan tray menus for filtering sandboxes and groups
- added a SandMan setting to restore either the active or default snapshot after automatic deletion, consistently across synchronous and asynchronous cleanup, with Snapshot Manager access and refresh controls

### Changed
- changed SandMan's Auto Expand Tree to preserve explicit group, sandbox, and process expansion choices while using the toggle as the default for items without saved state; Find bar Expand All and Collapse All remain one-time actions, and `Options/LegacyAutoExpandTree=true` retains the previous behaviour [#5491](https://github.com/sandboxie-plus/Sandboxie/pull/5491)
- validated compatibility with Windows build 29634 and updated DynData
- changed SandMan Trace Log auto scrolling overriding manual scrolling; it now pauses away from the bottom and provides an in-list resume button

### Fixed
- fixed SandMan File Panel column widths resetting when switching between boxes [#5473](https://github.com/sandboxie-plus/Sandboxie/issues/5473)
- fixed a bug that could cause the list of open handles to be reported incorrectly [#5502](https://github.com/sandboxie-plus/Sandboxie/pull/5502) (thanks NSShannon)
- fixed SandMan File Panel and Browse Files blocking Recycle Bin deletion of expanded folder trees, made file-name sorting case-insensitive, and made folders sort before files [#5499](https://github.com/sandboxie-plus/Sandboxie/issues/5499)
- fixed SandMan Box Groups collapsing during refreshes, restarts, and sandbox moves despite remembered group state [#5477](https://github.com/sandboxie-plus/Sandboxie/issues/5477)
- fixed driver incompatibility with latest Windows Insider build
- fixed SandMan File Panel treating registry hive log files such as `RegHive.LOG1` and `RegHive.LOG2` as descendants of `RegHive` because of their shared filename prefix, causing them to be omitted when deleting the selection together [#4788](https://github.com/sandboxie-plus/Sandboxie/issues/4788)
- fixed `BoxNameTitle` prefix buffer sizing for long sandbox aliases and combined alias/name titles
- fixed incorrect character and byte buffer-size handling in Start Menu shortcut data, window class-name queries, configuration reads, and SandMan driver-log retrieval [#5518](https://github.com/sandboxie-plus/Sandboxie/pull/5518)
- fixed Start Menu shortcut icon-path IPC buffer handling [#5517](https://github.com/sandboxie-plus/Sandboxie/pull/5517)
- fixed ApiTrace stack exhaustion on Cygwin and other alternate stacks by replacing callback-side formatting with a compact synchronous logging path, preserving legacy ordering and stack capture
- improved early stack symbol loading by retrying unresolved addresses after process discovery and refreshing the DbgHelp module list when needed
- fixed SandMan offering to install the DbgHelp add-on when enabling stack traces even though the add-on was already installed
- fixed 'ConfidentialBox=y' could trap the user on a black screen when trying to elevate a process



## [1.18.1 / 5.73.1] - 2026-07-26

### Added
- added `CopyNewer` file migration rules to refresh an existing sandbox copy from a newer host file, with SandMan rule editing support; it only applies to matching existing regular boxed files on normal opens, intentionally replacing their contents only when the host file has a newer last-write time
  - it does not apply to initial migration, directories, write-only paths, deleted files, or create/overwrite operations
- added option to use GUIDs as box name [5485](https://github.com/sandboxie-plus/Sandboxie/pull/5485)

### Changed
- updated Chromium_Elevation template now using specific 'RunServiceAsSystem=...' instead of 'RunServicesAsSystem=y' and added more service names
- improved SandMan INI setting validation and auto-completion with disabled-setting aliases, localized descriptions, context-aware warnings, and template-specific metadata and tooltips

### Fixed
- fixed incremental update mechanism fails to copy new files
- fixed 'RunServiceAsSystem=...' conflicts with 'UseSecurityMode=y'
- fixed 'CryptSvc' failing with 'RunServicesAsSystem=y'
- fixed SOCKS5 proxy password authentication failures caused by unsafe encrypted credential decoding, invalid credential length handling, locale-dependent encoding, and partial socket sends



## [1.18.0 / 5.73.0] - 2026-07-12

### Added
- added wildcard support for `RecoverFolder` and `AutoRecoverIgnore` patterns (`*`, `?`, `**`), matching across NT, DOS, and network-alias path forms in both DLL and SandMan [#3761](https://github.com/sandboxie-plus/Sandboxie/issues/3761) [#5318](https://github.com/sandboxie-plus/Sandboxie/issues/5318)
- added `UseAutoRecoverIgnoreForQuick=[y|n]` to apply `AutoRecoverIgnore` patterns to the Quick Recovery window (default: enabled) [#5278](https://github.com/sandboxie-plus/Sandboxie/issues/5278)
- added pending-change highlighting to SandMan Options and Settings dialogs; it indicates unapplied changes and not controls whose changes take effect immediately
  - `Options/HighlightPendingChanges` (default: enabled), configurable in Global Settings > Interface Config > User Interface

### Changed
- reworked the crash dump mechanism
- changed SandMan auto-delete recovery to reuse an already open recovery dialog as the delete decision dialog, regardless of filter state, instead of closing it or silently continuing with box deletion

### Fixed
- fixed Win32 process image path queries returning sandboxed paths, which could reveal that a process was running sandboxed [#5437](https://github.com/sandboxie-plus/Sandboxie/pull/5437)
- fixed expected non-user SID profile and shell lookup noise by suppressing matching SBIE1406/SBIE1412 and derivative SBIE1204 FileRootPath messages [#5422](https://github.com/sandboxie-plus/Sandboxie/pull/5422)
- fixed NT device path (`\Device\LanmanRedirector\...`) shown in popup notification instead of UNC form, causing garbled display and wrong recovery target [#711](https://github.com/sandboxie-plus/Sandboxie/issues/711)
- fixed "Close until all programs stop" permanently suspending recovery when clicked while no processes are running
- fixed SandMan Immediate Recovery blinking without showing the recovery window when the new-file event path and scanned recovery path differed only by capitalisation (e.g. `downloads` vs. `Downloads`)
- improved SandMan responsiveness during SBIE message and notification floods by batching UI updates and reducing expensive per-row rendering
- added workaround to Chrome settings reset, it can be disabled with 'UseChromeSecurePreferencesHack=n' [#5184](https://github.com/sandboxie-plus/Sandboxie/issues/5184) [#5286](https://github.com/sandboxie-plus/Sandboxie/issues/5286) [#5180](https://github.com/sandboxie-plus/Sandboxie/issues/5180)
  - this is more of a hack than an elegant solution, we make IsOS(OS_DOMAINMEMBER) return true and when accessing the host's "Secure Preferences" force a migration into the sandbox and remove all "*_encrypted_hash" entries
  - Note: this only works for settings and extensions; host credentials, cookies, passwords, etc. remain inaccessible from within the sandbox
  - if this is required, a manual workaround is required: `reg add "HKLM\SOFTWARE\Policies\Google\Chrome" /v ApplicationBoundEncryptionEnabled /t REG_DWORD /d 0 /f`
  - adapt for MS Edge (`SOFTWARE\Policies\Microsoft\Edge`), Brave, etc.
- fixed issue with DPAPI when running services as system in sandbox, this allows to access with Chrome host credentials, cookies, passwords, etc. when sandboxed
  - this requires to enable the elevation service to be sandboxed 'SandboxService=GoogleChromeElevationService' as system 'RunServicesAsSystem=y' and opening the SAM endpoint 'OpenSamEndpoint=y'
  - there is also a convenient template 'Template=Chromium_Elevation'
  - Note: each Chromium derivative has a different service name, like: MicrosoftEdgeElevationService, MicrosoftEdgeDevElevationService, MicrosoftCopilotElevationService, GoogleChromeElevationService, GoogleChromeDevElevationService, BraveElevationService



## [1.17.9 / 5.72.9] - 2026-06-15

### Changed
- updated bundled ImDisk driver to 3.0.3



## [1.17.8 / 5.72.8] - 2026-06-14

### Added
- added `DisableCustomTitleOpt=[process,][y|n]` to allow `[#]` Sandboxie title markers on windows with custom title bars (Delphi VCL, Qt, Electron) that were previously skipped to prevent DWM repaint CPU loops [#5387](https://github.com/sandboxie-plus/Sandboxie/issues/5387)

### Changed
- updated bundled ImDisk driver to 3.0.2 [#5419](https://github.com/sandboxie-plus/Sandboxie/issues/5419)

### Fixed
- fixed suppress logs for expected non-user SIDs [#5422](https://github.com/sandboxie-plus/Sandboxie/pull/5422)
- fixed SbieSvc.exe SBIE2218/2219 error when program is run as administrator [#5417](https://github.com/sandboxie-plus/Sandboxie/issues/5417)
- fixed explorer.exe crashes in Application Compartment when Huorong Security is installed [#5423](https://github.com/sandboxie-plus/Sandboxie/issues/5423)



## [1.17.7 / 5.72.7] - 2026-06-07

### Added
- added a Global Settings checkbox for `ForceBoxDocs` under Program Control > Force Process Options

### Changed
- disabled rich text acceptance in 'Edit ini Section' [baa6968](https://github.com/sandboxie-plus/Sandboxie/commit/baa6968420e0ebd6b4cd93821cf019fcd0e0fc35)
- extended completion system with context-aware filtering, improved INI key resolution, regex updates, and tooltip placement enhancements [6db2a04](https://github.com/sandboxie-plus/Sandboxie/commit/6db2a04f805b49a049b309212bfa8e3a8497ad99)

### Fixed
- fixed crash which sandboxed VMware caused by NtQueryDirectoryObject hook returning non-null-terminated strings and uninitialised padding bytes in OBJECT_DIRECTORY_INFORMATION structures, which caused QueryDosDeviceW to crash in wcscmp [#5390](https://github.com/sandboxie-plus/Sandboxie/issues/5390)
- added short-name fallback cache and heuristics [#5404](https://github.com/sandboxie-plus/Sandboxie/pull/5404)
- fixed add-on setup not working, introduced in a recent build
- fixed bug causing Powershell to wait infinitely only in Sandboxes with Data Protection, starting with version 1.17.4 [#5408](https://github.com/sandboxie-plus/Sandboxie/issues/5408)
- fixed import of encrypted boxes, which didn't yield encrypted images in v1.17.6 [#5399](https://github.com/sandboxie-plus/Sandboxie/issues/5399)
- fixed Editor Settings fuzzy matching not being applied, showing few/no completion entries, and table cell highlighting not updating
- fixed error enumerating and deleting folder [#5406](https://github.com/sandboxie-plus/Sandboxie/issues/5406)
- fixed black box import/export when 'ProtectAdminOnly=y' (default) and SandMan is not running as admin



## [1.17.6 / 5.72.6] - 2026-05-17

### Added
- added "(Administrator)" to the main window title when running with elevated privileges

### Changed
- improved box import/export behaviour [#5362](https://github.com/sandboxie-plus/Sandboxie/issues/5362)
- changed export/import format to store box config as `BoxName.ini` with `[BoxName]` section header instead of `BoxName/BoxConfig.ini`
  - import supports both old and new formats for backward compatibility
  - the new format is 1:1 compatible with portable boxes, allowing to just unpack an export archive and add the boxes as portable

### Fixed
- FIXED SECURITY ISSUE ID-40: issue with APC injection vulnerability
- fixed high CPU usage caused by DWM with applications using custom title bars (e.g. Delphi VCL)



## [1.17.5 / 5.72.5] - 2026-05-02

### Added
- added workaround for SBIE2205 OpenDesktop when requesting default desktop

### Fixed
- fixed Epic Games not launching [#5281](https://github.com/sandboxie-plus/Sandboxie/issues/5281) [#5303](https://github.com/sandboxie-plus/Sandboxie/issues/5303) [#5344](https://github.com/sandboxie-plus/Sandboxie/pull/5344)
- fixed box rename failing with "The parameter is incorrect" since 1.17.3, caused by multi-line section content being rejected by the new ContainsCRLF check in CIniFile::AddValue
- fixed renamed sandbox not being re-selected in the UI after a successful rename
- fixed sandboxed app tray icons not showing with `OpenWinClass=*` by proxying `Shell_NotifyIcon`; can be disabled with `UseShellNotifyIconProxy` (default enabled, supports `process` and `!process` selectors)
- fixed track WS_EX_TOPMOST extended style, detect topmost state changes, and use appropriate HWND_TOPMOST vs HWND_TOP ordering to ensure correct border visibility and z-order when topmost status changes [#5358](https://github.com/sandboxie-plus/Sandboxie/issues/5358)



## [1.17.4 / 5.72.4] - 2026-04-12

### Added
- added 'BlockLocalLoop=y' to block local loopback connections
- added Electron detection and SBIE2189 message with a troubleshooting option to set 'SpecialImage=chrome,program.exe' for the encountered application
- added automated Electron application detection heuristic, enabled by default; it can be disabled with 'UseElectronDetection=n'

### Changed
- hardware info protection can now be switched per process [#5271](https://github.com/sandboxie-plus/Sandboxie/issues/5271)
- driver now verifies certificates using UTC time instead of local time [#4241](https://github.com/sandboxie-plus/Sandboxie/issues/4241) [#5316](https://github.com/sandboxie-plus/Sandboxie/issues/5316)

### Fixed
- fixed issue with volatile configuration update
- fixed, added missing WaitServiceState, resolves "LINE fails to launch" / NO_SIGNATURE [#5306](https://github.com/sandboxie-plus/Sandboxie/issues/5306)
- fixed release Ipc_Handles_CritSec on Ipc_GetName failure in NtQueryDirectoryObject [#5326](https://github.com/sandboxie-plus/Sandboxie/pull/5326)
- fixed the user interfaces of all WebView2 applications built with Tauri are unresponsive [#5327](https://github.com/sandboxie-plus/Sandboxie/issues/5327)
- fixed race condition BSoD during driver unload [#5329](https://github.com/sandboxie-plus/Sandboxie/pull/5329)
- fixed Key_MergeSubkeys logic verification [#5301](https://github.com/sandboxie-plus/Sandboxie/issues/5301)
- fixed issue with File_WaitNamedPipe in Application Compartment mode

### Removed
- removed deprecated 'UseElectronWorkaround=y' option



## [1.17.3 / 5.72.3] - 2026-03-29

### Added
- added configurable window location settings to control which monitor main, non-main, file recovery, and notification windows open on, including a selectable fallback mode [#4536](https://github.com/sandboxie-plus/Sandboxie/issues/4536) [#5238](https://github.com/sandboxie-plus/Sandboxie/pull/5238)
  - Global Settings > Interface Config > Window Options
- added "Label only" border mode option (`onlbl`, `ttllbl`, `alllbl`) that hides the coloured border frame and shows only the sandbox name (or alias) label [#5239](https://github.com/sandboxie-plus/Sandboxie/pull/5239)
- added MIDI workaround template for Windows 11 [#5183](https://github.com/sandboxie-plus/Sandboxie/issues/5183) [#5203](https://github.com/sandboxie-plus/Sandboxie/issues/5203#issuecomment-3938495163) (thanks xsmolasses)
- added new tray customisation options (Global Settings > Shell Integration > System Tray): [#5254](https://github.com/sandboxie-plus/Sandboxie/pull/5254)
  - "Show icons in tray context menu" (`Options/TrayIcons`) - controls whether custom sandbox icons are displayed in the tray menu
  - "Show box alias name instead of box name in tray" (`Options/TrayUseAlias`) - displays the configured alias/display name in both compact and regular tray menus
  - "Show sandbox status as tooltip in tray list" (`Options/TrayStatusTip`) now supports tri-state behaviour: unchecked = never, partial = while Ctrl or Shift is held (default), checked = always
  - "Show overlay icons for boxes in tray list" (`Options/TrayOverlayIcons`) - shows the same box-state overlays used in the main sandbox list (no-force, disk image mounted/unmounted, RAM disk, auto-delete) on tray icons in both the compact widget and the regular context menu
- added border capture exclusion via `HideBordersFromCapture`
  - keeps border frames and labels out of screenshots and screen recordings; defaults to `CoverBoxedWindows`
- added border label width and taskbar clipping options
  - configurable via `BorderColor` label width and `BorderExcludeTaskbar`
- added `UseFakeShellDispatch` option to provide synthetic `IShellDispatch` fallback (may fix some WebView2 issues)
  - can be disabled per process via `UseFakeShellDispatch=process,n`
- added `Template_OnScreenKeyboard` (Windows 11) to fix On-Screen Keyboard freezes when used with sandboxed programs

### Changed
- reduced constant GUI CPU usage by caching custom `BoxIcon` resolution in the sandbox model instead of reloading icon resources on refresh
- throttled internet connectivity check in SandMan main timer to once every 60 seconds and cache the result
  - updater only runs when device has internet connectivity, eliminating wasted network attempts and reducing repeated `HKLM\\SYSTEM\\Setup\\SystemSetupInProgress` registry checks
- changed duplicate sandbox behaviour so active box aliases also receive the "Copy" suffix on duplication
- changed tray sandbox/group ordering to mirror sandbox list mode (manual / ascending / descending), including group ordering
- improved tray/sandbox submenu icon caching by resolving `DblClickAction` target paths (`GetCommandFile`) only on cache misses and caching `LoadWindowsIcon(path,index)` results for Run/Start menu entries, reducing repeated system icon extraction when opening menus
- improved border rendering

### Fixed
- fixed false "Some changes haven't been saved yet" prompt when leaving Network Options with unlisted-process network mode set to non-default
- fixed duplicated boxes not preserving the original box group assignment
- fixed crash when double-clicking on a group's empty path/command line [#5253](https://github.com/sandboxie-plus/Sandboxie/pull/5253)
- fixed compact tray box list clipping long sandbox names; width is now measured precisely per item using font metrics and scales correctly at any DPI [#5254](https://github.com/sandboxie-plus/Sandboxie/pull/5254)
- fixed WOW64 registry view inheritance for relative key opens in `SbieDll`, preserving parent `KEY_WOW64_32KEY/KEY_WOW64_64KEY` semantics across `NtOpenKey`/`NtCreateKey` [#5171](https://github.com/sandboxie-plus/Sandboxie/issues/5171) [#5244](https://github.com/sandboxie-plus/Sandboxie/pull/5244)
- fixed handle leak in `ScanStartMenu`: `IShellLinkW` and `IPersistFile` COM interfaces were never released in `ResolveShortcut`, permanently retaining handles (file, registry, icon) for every `.lnk` shortcut scanned; replaced raw pointers with `CComPtr` to ensure `Release()` on all exit paths
- fixed parsing logic for `ClosedClsid` and `ClosedRT` settings [#5263](https://github.com/sandboxie-plus/Sandboxie/pull/5263)
- FIXED SECURITY ISSUE ID-32: EditPassword hash entropy loss, new passwords will be salted SHA-256 and Base64-encoded
  - Note: this fix only affects new passwords, existing ones remain weak
- FIXED SECURITY ISSUE ID-33: local Denial of Service (DoS) vulnerability exploitable by sandboxed process CVE-2026-32603 (reported by sammy12342)
- FIXED SECURITY ISSUE ID-34: Sandboxie-Plus EditAdminOnly bypass via INI CRLF injection CVE-2026-34458 (reported by sammy12342)
- FIXED SECURITY ISSUE ID-35: issues with GetRawInputDeviceInfoSlave CVE-2026-34459 (reported by sammy12342)
- FIXED SECURITY ISSUE ID-36: issue with RunSbieCtrl CVE-2026-34461 (reported by Yanchon918s)
- FIXED SECURITY ISSUE ID-37: name validation in ProcessServer handlers CVE-2026-34462 (reported by Yanchon918s)
- FIXED SECURITY ISSUE ID-38: parameter validation in NamedPipeServer CVE-2026-34464 (reported by Yanchon918s)
- FIXED SECURITY ISSUE ID-39: local privilege escalation via TOCTOU in UpdUtil add-on installation CVE-2026-34596 (reported by sammy12342)



## [1.17.2 / 5.72.2] - 2026-02-18

### Added
- added border label alias support

### Changed
- improved border mode UI labels and exposed `all` mode in the selector
- reworked `Rename Sandbox` dialog in SandMan: added dedicated alias controls, persisted `Hide alias` preference, improved stable/dynamic dialog resizing, and disabled alias is now saved as `BoxAliasDisabled` [#4657](https://github.com/sandboxie-plus/Sandboxie/pull/4657) [#5231](https://github.com/sandboxie-plus/Sandboxie/pull/5231)

### Fixed
- fixed border overlay getting stuck when border label text is disabled (`no` mode) [#5230](https://github.com/sandboxie-plus/Sandboxie/pull/5230)
- fixed stale focused-window border visibility when foreground window becomes invalid/invisible
- fixed `all` border mode opacity updates to consistently apply configured alpha
- fixed duplicate Name column appearing in the Config Dump tab under Template Settings [#4900](https://github.com/sandboxie-plus/Sandboxie/issues/4900)  [#5232](https://github.com/sandboxie-plus/Sandboxie/pull/5232)



## [1.17.1 / 5.72.1] - 2026-02-16

### Fixed
- fixed regression SbieSvc IPC failing on Windows 10 introduced in 1.17.0 [#5226](https://github.com/sandboxie-plus/Sandboxie/issues/5226)
- fixed regression Microsoft Edge failing to fully terminate on close
- fixed crash in Vintage View mode
- fixed logic for chkNotUntrusted and chkCreateToken



## [1.17.0 / 5.72.0] - 2026-02-16

### Added
- added icons to Sandboxie service applications [#5160](https://github.com/sandboxie-plus/Sandboxie/issues/5160#issuecomment-3706138019)
- added name of sandbox in the border [#3746](https://github.com/sandboxie-plus/Sandboxie/issues/3746)
- added global option 'ForceBoxDocs=y', this forces all programs opening a file from a boxed path to the appropriate sandbox
- added new box border mode 'all': when active, the border is shown for all windows of sandboxed processes, not only for the one in focus
- added missing serial number support to SbieCtrl
- added mechanism to export/import multiple boxes at once
- added 'UseAlternateIpcNaming=y', instead of using a separated NT object namespace, sandboxed objects get a name suffix
  - Note: this mode can only be used with Application Compartment boxes, as the SbieDrv would otherwise block access

### Changed
- validated compatibility with Windows build 28020 and updated DynData
- when 'UseCreateToken=y', we always use 'CopyTokenAttributes=y' to fix UWP issues
  - to force 'UseCreateToken=y', 'SandboxieAllGroup=y' is the new default
- 'NoUntrustedToken=y' can now be set in box options
- reworked LPC server implementation in SbieSvc, to-do: switch to ALPC
- improved Application Compartment IPC handling
- improved RenameSection handling to preserve comments and original section order [#5220](https://github.com/sandboxie-plus/Sandboxie/pull/5220)

### Fixed
- fixed failure to mount registry when starting a UWP application sandboxed
- fixed API CryptUnprotectData returning a wrong ppszDataDescr [#5191](https://github.com/sandboxie-plus/Sandboxie/issues/5191)
- fixed handle leak in SbieDll.dll
- fixed issue with switching sandbox sorting in the view [#5201](https://github.com/sandboxie-plus/Sandboxie/pull/5201) (thanks Catreap)
- fixed Microsoft Edge 144 crashes in Application Compartment boxes [#5188](https://github.com/sandboxie-plus/Sandboxie/issues/5188)
- fixed File Searching bar crashes when performing multiple searches within a sandbox [#5166](https://github.com/sandboxie-plus/Sandboxie/issues/5166) [#5221](https://github.com/sandboxie-plus/Sandboxie/pull/5221)



## [1.16.9 / 5.71.9] - 2026-01-02

### Added
- added Norwegian Bokmål translations [#5141](https://github.com/sandboxie-plus/Sandboxie/issues/5141) (thanks divinity76)
- added user interface: highlight last used box [#5054](https://github.com/sandboxie-plus/Sandboxie/issues/5054)

### Changed
- added 'ClosedClsid={9BA05972-F6A8-11CF-A442-00A0C90A8F39}' to the default COM template to block ShellWindows

### Fixed
- fixed incompatibility with Thunderbird 146
- fixed sound issue in confidential boxes without the "less confidential template"
- fixed issues with proxy tester (failed on non-English Windows due to the localisation of ping.exe)
- fixed WinMerge freezing because of registry reading issues [#5122](https://github.com/sandboxie-plus/Sandboxie/issues/5122)
- fixed Firefox causing AppModel-Runtime error(s) in Event Viewer [#5135](https://github.com/sandboxie-plus/Sandboxie/issues/5135)
- fixed Tor Browser tab crashes in highest security level [#5116](https://github.com/sandboxie-plus/Sandboxie/issues/5116)
- fixed Chrome Portable window tooltip getting stuck [#5051](https://github.com/sandboxie-plus/Sandboxie/issues/5051)
- fixed BSoD (0x50) in SbieDrv.sys during high-load GPU process creation on Windows Server 2022 [#5149](https://github.com/sandboxie-plus/Sandboxie/issues/5149)
- fixed OfficeClickToRun.exe crashes preventing WINWORD.EXE from working properly [#5153](https://github.com/sandboxie-plus/Sandboxie/issues/5153)
- fixed prolonged lag when uninstalling/deleting software installed exclusively within the sandbox environment [#5028](https://github.com/sandboxie-plus/Sandboxie/issues/5028)



## [1.16.8 / 5.71.8] - 2025-11-24

### Added
- added file search/filter, can be opened with Ctrl+F in the file panel
- added UI for 'ProtectAdminOnly=y/n'

### Fixed
- fixed issue with SbieApi_QueryDrvInfo in 32-bit SbieDll.dll causing improper certificate warning



## [1.16.7 / 5.71.7] - 2025-11-16

### Added
- added checkbox for 'NoRestartOnPCA=y' to the box options

### Changed
- reverted default 'UseWin32kHooks=y' back to 'n' as it caused issues with other apps

### Fixed
- fixed 'OpenWndStation=y' not working with 'SandboxieAllGroup=y'
- FIXED SECURITY ISSUE ID-28: missing parameter validation in SbieIniServer (thanks DepthFirstDisclosures)
- FIXED SECURITY ISSUE ID-29: issue with certificate parsing (thanks pentester.z)
- FIXED SECURITY ISSUE ID-30: issue retrieving driver info (thanks pentester.z)
- FIXED SECURITY ISSUE ID-31: improved named syscall invocation when using WoW64 (thanks pentester.z)
- fixed potential handle leak in SbieDll.dll related to SbieApi_DeviceHandle [#5097](https://github.com/sandboxie-plus/Sandboxie/issues/5097)



## [1.16.6 / 5.71.6] - 2025-11-10

### Changed
- 'UseWin32kHooks=y' is now the default for all processes, greatly improving compatibility with Electron apps

### Fixed
- fixed driver connection failure on Windows 7 [#5068](https://github.com/sandboxie-plus/Sandboxie/issues/5068)
- fixed Actual Budget incompatibility [#5071](https://github.com/sandboxie-plus/Sandboxie/issues/5071)
- fixed incompatibility with Firefox Nightly 146



## [1.16.5 / 5.71.5] - 2025-11-04

### Added
- Enhanced INI Editor: Major improvements to the "Edit INI Section" dialog
  - Dedicated Editor Settings: A new "Editor Settings" window for configuring all INI editor behaviour
  - Setting Validation: INI keys are now visually validated against `SbieSettings.ini` to catch configuration errors (1.16.2)
  - Contextual Tooltips: Tooltips for INI keys with metadata sourced from `SbieSettings.ini`, and configurable verbosity levels (1.16.2, 1.16.4)
  - Auto-completion: Auto-completion for INI keys using `SbieSettings.ini` as a reference, with a consent-based opt-in system (1.16.3)
  - New Configuration Options: [`Sandboxie-Plus.ini`]
    - `Options/ValidateIniKeys` bool - enable/disable INI key validation (default: true) (1.16.2)
    - `Options/EnableIniTooltips` int - control INI tooltip verbosity: 0=No tooltips, 1=Basic info, 2=Full details (1.16.2)
    - `Options/EnablePopupTooltips` int - control popup tooltip verbosity: 0=No tooltips, 1=Basic info, 2=Full details (1.16.4)
    - `Options/AutoCompletionConsent` bool - user consent for the auto-completion feature (1.16.3)
    - `Options/EnableAutoCompletion` int - auto-completion mode: 0=Disabled, 1=Manual/Case, 2=Auto/Case (1.16.3)
    - `Options/EnableFuzzyMatching` bool - enable fuzzy matching for auto-completion (1.16.3)
  - Customisation via `SbieSettings.user.ini`:
    - Users can now make additional customisations using the `SbieSettings.user.ini` file to fine-tune the configuration further (1.16.3)
    - For more detailed guidance on configuring these options, please refer to the comments in the `SbieSettings.ini` file. This includes explanations of all new and existing settings, providing clarity for advanced configurations
- preserve custom box colours: colours will now persist even after changing the `Box Type Preset` [#5025](https://github.com/sandboxie-plus/Sandboxie/pull/5025) (thanks Pinefone)
- added alpha transparency to sandbox border settings [#5037](https://github.com/sandboxie-plus/Sandboxie/pull/5037)
- user interface: start with all groups collapsed [#5052](https://github.com/sandboxie-plus/Sandboxie/issues/5052)
- user interface: added menu option to collapse/expand groups [#5053](https://github.com/sandboxie-plus/Sandboxie/issues/5053)

### Changed
- support certificates can now contain multiple HwID's to simplify handling
- context menu icon upgrade [#5038](https://github.com/sandboxie-plus/Sandboxie/issues/5038)
- improved Win32 syscall handling; when `UseWin32kFilterTable=y` is set the `KeServiceDescriptorTableFilter` will be used instead of `KeServiceDescriptorTableShadow` where appropriate [EXPERIMENTAL]
- improved default toolbar loadout

### Fixed
- fixed BindAdapter reliability when VPN/bound adapter is disconnected [#5055](https://github.com/sandboxie-plus/Sandboxie/pull/5055) [#4896](https://github.com/sandboxie-plus/Sandboxie/issues/4896)
- fixed WOW6432Node bug, becomes `HKLM\SOFTWARE\WOW6432Node\WOW6432Node` upon necessary creation of a 2nd non-existent subkey [#5057](https://github.com/sandboxie-plus/Sandboxie/issues/5057)
- fixed PowerShell being able to launch an executable inside a folder that was added to program control [#5027](https://github.com/sandboxie-plus/Sandboxie/issues/5027)



## [1.16.4 / 5.71.4] - 2025-10-02

### Added
- added option to block non-administrative session leader (SandMan.exe or SbieCtrl.exe) from accessing encrypted box data
  - Note: this is now enabled by default; to disable it use `ProtectAdminOnly=n`

### Changed
- improved checks in `Thread_CheckObject_CommonEx` for encrypted boxes

### Fixed
- fixed Sandboxie-Plus 1.16.3 failing to connect to driver on Windows Preview build 27943 [#5003](https://github.com/sandboxie-plus/Sandboxie/issues/5003)
- fixed Signal crashes



## [1.16.3 / 5.71.3] - 2025-09-08

### Changed
- reworked driver imports to work on Windows 7 despite being built with VS2022 [#4942](https://github.com/sandboxie-plus/Sandboxie/issues/4942)
- improved dark mode colour pattern
- switched to Qt 6.8.3 with [Windows 7 compatibility patches](https://github.com/crystalidea/qt6windows7)
- validated compatibility with Windows build 27934 and updated DynData

### Fixed
- fixed 1.16.2 = tray menu missing in action [#4940](https://github.com/sandboxie-plus/Sandboxie/issues/4940)
- fixed UAC prompt layout at higher DPI in secure desktop [#4953](https://github.com/sandboxie-plus/Sandboxie/issues/4953) (thanks gexgd0419)
- fixed RTL layout for Arabic in UAC prompt dialog [#4957](https://github.com/sandboxie-plus/Sandboxie/pull/4957) (thanks gexgd0419)
- fixed 1.16.1 dark mode help popup window with light colour background [#4903](https://github.com/sandboxie-plus/Sandboxie/issues/4903)
- fixed network option changes not persisting after switching to another tab [#4899](https://github.com/sandboxie-plus/Sandboxie/issues/4899)
- fixed installer cleaning up obsolete files [#4934](https://github.com/sandboxie-plus/Sandboxie/issues/4934)
- fixed window not showing up after restart as admin

### Removed
- removed obsolete code which was long superseded by new implementations



## [1.16.2 / 5.71.2] - 2025-07-28

### Added
- added toggleable INI key validation to "Edit ini Section" [#4915](https://github.com/sandboxie-plus/Sandboxie/pull/4915) (thanks offhub)
  - added toggleable per-key tooltip support [#4928](https://github.com/sandboxie-plus/Sandboxie/pull/4928) (thanks offhub)
- added option to use the new Qt Windows 11 style on SandMan [#4927](https://github.com/sandboxie-plus/Sandboxie/pull/4927) (thanks LumitoLuma)

### Changed
- ImBox no longer updates container file timestamps when accessing an encrypted box volume

### Fixed
- fixed Windows 11 24H2 causing Firefox Portable 141.0 to stop responding upon starting it sandboxed [#4920](https://github.com/sandboxie-plus/Sandboxie/issues/4920)
- FIXED SECURITY ISSUE ID-27: leak of encrypted sandbox key during password change (backported hardened ImBox from MajorPrivacy) CVE-2025-54422 (thanks love-code-yeyixiao)
- fixed Firefox Nightly sandbox hook errors

### Removed
- removed obsolete Bullguard Internet Security template
- removed obsolete Bsecure CloudCare template
- removed obsolete CyberPatrol template



## [1.16.1 / 5.71.1] - 2025-07-06

### Added
- added UI Font in settings windows [#4894](https://github.com/sandboxie-plus/Sandboxie/pull/4894) (thanks srdr0p)

### Changed
- updated toolset to MSVC_2022 as the GitHub CI runner 2019 is being discontinued
  - Note: **this drops Windows 7 and 32-bit OS support** as they are no longer being supported by the 2022 toolset
- switched to Qt6 (which also does not support Windows 7)

### Fixed
- fixed incomplete directory in links when creating shortcuts [#4882](https://github.com/sandboxie-plus/Sandboxie/issues/4882)
- fixed BindAdapter still enjoying internet access when bound adapter (VPN) is disabled [#4896](https://github.com/sandboxie-plus/Sandboxie/issues/4896)
- fixed issue when calling GetFullPathName() with a string starting with a (back)slash [#4867](https://github.com/sandboxie-plus/Sandboxie/issues/4867)
- fixed some of the UI bound with the install language ID [#4859](https://github.com/sandboxie-plus/Sandboxie/issues/4859)
- fixed bad UAC prompt layout [#4863](https://github.com/sandboxie-plus/Sandboxie/issues/4863)
- fixed "Run Un-Sandboxed" option ignored when Mark of the Web forcing is enabled [#4856](https://github.com/sandboxie-plus/Sandboxie/issues/4856)



## [1.16.0 / 5.71.0] - 2025-06-03

### Added
- added option to copy HwID from the support page
- added 'ForceMarkOfTheWeb=y' and 'MarkOfTheWebBox=BoxName' options to force all files with the Mark of the Web into a preset sandbox
- added wildcard support with ForceProcess [#2603](https://github.com/sandboxie-plus/Sandboxie/issues/2603)
- added support for proper text scaling in the 'Type' dropdown on the Trace Log page to prevent truncation when display scaling is on [#4812](https://github.com/sandboxie-plus/Sandboxie/pull/4812) (thanks wzxjohn)
- added missing virtualization to EventPair and KeyedEvent objects
- added filtering and virtualization to Timer objects
- added option to create virtual sandboxes (not stored in Sandboxie.ini)
- added option 'UseSandboxieUAC=y' to use Sandboxie's own UAC stand-in prompt instead of the system default one
  - Note: the new UAC prompt also offers the option to grant only fake admin privileges to the application

### Changed
- refactored **DNS Filter logic** to enable filtering even if no DNS resolution occurs or no valid IP address is returned [#4811](https://github.com/sandboxie-plus/Sandboxie/pull/4811) (thanks wzxjohn)
  - previously, DNS Filter only applied if a DNS request was made and a valid response (e.g. IP address) was received
  - this caused issues such as failed modifications for unresolved domains and potential information leakage due to DNS requests during filtering
- enabled /GS for all components
- enabled /CETCOMPAT for the driver
- reworked INI handling [#4492](https://github.com/sandboxie-plus/Sandboxie/issues/4492)
  - added 'ImportBox=C:\Path\To\Box.ini'
  - added mechanism to create virtual config section in the driver without the need for an INI file
- improved Move Sandbox menu [#4819](https://github.com/sandboxie-plus/Sandboxie/issues/4819)

### Fixed
- fixed Sandboxie taskbar remaining visible despite entering full-screen mode in Firefox 138+ [#4761](https://github.com/sandboxie-plus/Sandboxie/issues/4761)
- fixed redundant options when deleting multiple boxes [#4817](https://github.com/sandboxie-plus/Sandboxie/issues/4817)
- fixed Sandboxie Plus closing unexpectedly
- fixed page display abnormality [#4810](https://github.com/sandboxie-plus/Sandboxie/issues/4810)
- fixed working directory when running program from context menu on Windows 11 [#4844](https://github.com/sandboxie-plus/Sandboxie/pull/4844) (thanks micbou)



## [1.15.12 / 5.70.12] - 2025-05-01

### Added
- added Indonesian translation to the Plus UI [4bad4d1](https://github.com/sandboxie-plus/Sandboxie/commit/4bad4d190a90a6329d549e5a31ca8ee13b4eb9a1) (thanks ???)
- added template for WeType Input Method (IME) [#4715](https://github.com/sandboxie-plus/Sandboxie/pull/4715) (thanks bot-1450)
- added host name support to proxy configuration (looking up host at WSA_Startup)
- instead of binding to IP, Sandboxie can now bind to adapter (resolving IPs at WSA_Startup)
- added support for %ProgramFiles(x86)% variable [#2402](https://github.com/sandboxie-plus/Sandboxie/issues/2402)
- added TemplateDefaultFolders containing all the default paths to be created in a privacy enhanced box

### Changed
- changed sorting method for nested sandbox groups in the Move Sandbox list [#4615](https://github.com/sandboxie-plus/Sandboxie/issues/4615)
- name and HwID information in the Support tab are now hidden by default but can be toggled as needed [#4714](https://github.com/sandboxie-plus/Sandboxie/pull/4714)
- added alternative proxy relay implementation (instead of hacking existing sockets it starts relay threads) [EXPERIMENTAL]

### Fixed
- fixed BoxAlias missing from the 'run in box' selection prompt [#4709](https://github.com/sandboxie-plus/Sandboxie/issues/4709)
- fixed Ctrl+F collapsing all expanded box groups [#4708](https://github.com/sandboxie-plus/Sandboxie/issues/4708)
- FIXED SECURITY ISSUE ID-26: added security checks to registry set/get functions CVE-2025-46713, CVE-2025-46714, CVE-2025-46716, CVE-2025-46715 [5a6a2f7](https://github.com/sandboxie-plus/Sandboxie/commit/5a6a2f7f8a99eb9d36906b73bc883ebc4c268cc4) (thanks sgayou)
- fixed issue in Pool_Alloc [5a6a2f7](https://github.com/sandboxie-plus/Sandboxie/commit/5a6a2f7f8a99eb9d36906b73bc883ebc4c268cc4)
- fixed SbieCtrl.exe and SandMan.exe causing a constant 3 MB/s IO rate [#4693](https://github.com/sandboxie-plus/Sandboxie/issues/4693)
- fixed Tencent TIM template preventing drag and drop maneuvers [#4688](https://github.com/sandboxie-plus/Sandboxie/issues/4688)
- improved responsiveness for huge Sandboxie.inis further [#4573](https://github.com/sandboxie-plus/Sandboxie/issues/4573)
- fixed missing crucial AppData\Roaming\Microsoft folder in Data Protection Box [#4711](https://github.com/sandboxie-plus/Sandboxie/issues/4711)
- fixed time speeding errors in Sandboxie and added time function hooks [#4721](https://github.com/sandboxie-plus/Sandboxie/pull/4721) (thanks pwnmelife)
- fixed an issue where the translation string of the protocol selection was saved in the configuration file
- fixed box picker icon
- fixed toolbar language obeying UI language changes [#4726](https://github.com/sandboxie-plus/Sandboxie/issues/4726)
- fixed PingInfoView compatibility [#4718](https://github.com/sandboxie-plus/Sandboxie/issues/4718)
- fixed CollectProducts() looping if no uninstall key is found [#4753](https://github.com/sandboxie-plus/Sandboxie/issues/4753)
- fixed crashes with SbieDll.dll [#4754](https://github.com/sandboxie-plus/Sandboxie/issues/4754)
- fixed OneDrive triggering downloads when creating shortcuts [#4663](https://github.com/sandboxie-plus/Sandboxie/issues/4663) [4750](https://github.com/sandboxie-plus/Sandboxie/pull/4750) (thanks WZ-Tong)

### Removed
- removed the not-working "delete content" button [#4720](https://github.com/sandboxie-plus/Sandboxie/pull/4720) (thanks habatake)



## [1.15.11 / 5.70.11] - 2025-04-16

### Fixed
- fixed issue with SboxHostDll.dll failing to be injected into OfficeClickToRun.exe



## [1.15.10 / 5.70.10] - 2025-04-15

### Added
- added 'BindAdapterIP=192.168.100.123' and/or 'BindAdapterIP=::ffff:c0a8:647b' to force sandboxed programs to use a defined host IP
  - Note: if the IP is not bound to one of the host's NICs the connections will fail
  - the configuration can be set per process, e.g. 'BindAdapterIP=program.exe,192.168.100.123', but only in the INI, not in the UI

### Changed
- greatly improved handling of Patreon certificates
- improved certificate tab; serial entry is now always visible, and the certificate text edit as well, though it does not show the critical information UPDATE_KEY/SIGNATURE, only on mouse click the full data is displayed
- streamlined application of new certificates

### Fixed
- fixed Firefox 137 throwing SBIE2328 errors in Sandboxie Plus v1.15.9 [#4652](https://github.com/sandboxie-plus/Sandboxie/issues/4638) [#4652](https://github.com/sandboxie-plus/Sandboxie/issues/4652) [#4640](https://github.com/sandboxie-plus/Sandboxie/issues/4640)
- fixed SbieShellExt.dll missing in 1.15.9
- fixed Process_GetCommandLine causing memory leak [#4658](https://github.com/sandboxie-plus/Sandboxie/issues/4658)
- fixed Thunderbird 102.15.1 add-on blockage in Sandboxie Plus v1.15.9 [#4653](https://github.com/sandboxie-plus/Sandboxie/issues/4653)
- fixed invoking SetParent change window to message-only window [#4656](https://github.com/sandboxie-plus/Sandboxie/issues/4656)
- fixed issue with Unicode names when retrieving an evaluation certificate
- fixed delete content message box to always appear on top [#4673](https://github.com/sandboxie-plus/Sandboxie/issues/4673)



## [1.15.9 / 5.70.9] - 2025-04-02

### Added
- added new sandbox duplication function that duplicates entire sandboxes including files [#4542](https://github.com/sandboxie-plus/Sandboxie/issues/4542)
- added new insecure debug option 'OpenAllSysCalls=y'
- added template for WindowGrid
- added new certificate type [DEVELOPER](https://xanasoft.com/product/sandboxie-plus-developer/); it deactivates the user mode component verification, but can only be used in node-locked form
  - Note: all current and future holders of Contributor or Eternal/Huge certificates are eligible to receive a free Dev Key; please request by email if required
- added mechanism to update only Templates.ini
- added warning if a sandbox is put in the root of a partition [#4582](https://github.com/sandboxie-plus/Sandboxie/issues/4582)


### Changed
- when no proxy for a given IP type is configured, the connections fail
  - this change prevents IP leakage when running dual stack IPv4 and IPv6, but having only one proxy type configured
- INI editor is no longer reset when saving
- DisableWinNtHook can now be changed without a driver reload
- disabled update checks if no internet connectivity is detected

### Fixed
- fixed text encoding issue in the box delete/remove confirmation dialog [#4591](https://github.com/sandboxie-plus/Sandboxie/issues/4591)
- fixed duplication of template settings if the the box settings/type is changed [#4595](https://github.com/sandboxie-plus/Sandboxie/issues/4595)
- fixed bug when uninstalling [#4540](https://github.com/sandboxie-plus/Sandboxie/issues/4540)
- fixed Golang Cmd.Run() doesn't return when running in Sandboxie [#4538](https://github.com/sandboxie-plus/Sandboxie/issues/4538)
  - fixed a generic handle duplication which may help many other applications as well
- improved responsiveness for huge Sandboxie.inis [#4573](https://github.com/sandboxie-plus/Sandboxie/issues/4573)
- fixed Sandboxie freezes/crashes in certain installations [#4537](https://github.com/sandboxie-plus/Sandboxie/issues/4537)
  - when SandMan hangs and gets terminated, on next start, it it will ask to disable update scanning for software compatibility checks
- fixed issue with hook monitor display
- fixed issue with INI section editing, Esc no longer closes the window
- fixed hooking issues introduced in Firefox 137 Nightly [#4522](https://github.com/sandboxie-plus/Sandboxie/issues/4522)
- fixed issue with insecure debug option 'OriginalToken=y'
- fixed box group name accepting line breaks [#4608](https://github.com/sandboxie-plus/Sandboxie/issues/4608)
- fixed paths selected from the path selection drop-down menu in the New Box Wizard return a "not a valid path" error [#4611](https://github.com/sandboxie-plus/Sandboxie/issues/4611)
- FIXED SECURITY ISSUE ID-25: new method of exploiting HostInjectDll mechanism for local privilege escalation (thanks hg421)



## [1.15.8 / 5.70.8] - 2025-03-12

### Changed
- added 'Creation Time' column to snapshot manager (thanks PenXLa) [#4555](https://github.com/sandboxie-plus/Sandboxie/pull/4555)
- improved sandbox deletion confirmation prompt (thanks PenXLa) [#4561](https://github.com/sandboxie-plus/Sandboxie/pull/4561)
- updated online updater
- added [ImDisk 3.0](https://github.com/DavidXanatos/ImDisk/releases/tag/v3.0.0) driver to Sandboxie Plus installer (x64 only)

### Fixed
- fixed "WriteFilePath" not working correctly [#4553](https://github.com/sandboxie-plus/Sandboxie/issues/4553)
- fixed an issue where Box Notes deleted matching lines when saved [#4547](https://github.com/sandboxie-plus/Sandboxie/issues/4547)



## [1.15.7 / 5.70.7] - 2025-02-23

### Added
- service can now log monitor events as well

### Changed
- updated Notepad++ template to work in Sandboxie Classic
- updated MiscHelpers.dll, improved finder

### Fixed
- fixed obsolete entries in the Sandboxie Plus installer
- fixed dysfunctional shortcuts created by 'Run from Start Menu' [#4502](https://github.com/sandboxie-plus/Sandboxie/issues/4502)
- fixed potential BSoD issue with driver in low resource conditions
- fixed a crash in NsiAllocateAndGetTable (thanks tzf-omkey) [#4511](https://github.com/sandboxie-plus/Sandboxie/issues/4511)
- fixed a memory leak when device change notification is received by a sandboxed process
- fixed a memory leak in NtQueryDirectoryFile hook occurring in privacy enhanced boxes [#4509](https://github.com/sandboxie-plus/Sandboxie/issues/4509)



## [1.15.6 / 5.70.6] - 2025-02-03

### Added
- added generic troubleshooting script for SBIE2224: Sandboxed program has crashed
  - Note: this also provides a workaround for Viber messenger
- added debug option "DropChildProcessToken=program.exe,y" to not set a child process token (useful to debug green boxes)
- added missing hook to NtQueryInformationByName

### Changed
- reworked CreateDesktop handling to fix browser-related issues

### Fixed
- fixed Sandboxie Plus data folder issues after updating to version 1.15.5
- fixed prolonged locks in the troubleshooting engine
- fixed Adobe Acrobat Reader crashes in compartment boxes [#4363](https://github.com/sandboxie-plus/Sandboxie/issues/4363)
- fixed Viber crashes [#4298](https://github.com/sandboxie-plus/Sandboxie/issues/4298)
- fixed qutebrowser compatibility with Sandboxie [#4419](https://github.com/sandboxie-plus/Sandboxie/issues/4419)
- fixed ApiTrace preventing program launches in version 1.15.5 [#4488](https://github.com/sandboxie-plus/Sandboxie/issues/4488)
- fixed BSoD when using OpenWndStation=y on Windows 10 with apps that call CreateDesktopW/A



## [1.15.5 / 5.70.5] - 2025-01-27

### Added
- added 'HookTrace=y' to debug API hooking

### Changed
- moved Sandboxie Plus data folder from %LOCALAPPDATA%\\Sandboxie-Plus to %LOCALAPPDATA%\\Xanasoft\\Sandboxie-Plus
  - Note: the folder will be moved automatically. When downgrading to an older version it needs to be moved back manually.
- re-ordered box context menu options [#4444](https://github.com/sandboxie-plus/Sandboxie/issues/4444)

### Fixed
- fixed crash when pressing run as admin with non-advanced view
- fixed WerFault.exe errors for all applications on the latest Windows 11 ARM64 [#4422](https://github.com/sandboxie-plus/Sandboxie/issues/4422)
- fixed issue preventing x64 executables from running on ARM64 [#4415](https://github.com/sandboxie-plus/Sandboxie/issues/4415)
- fixed issue with process self-termination
- fixed msedge_elf.dll not found on Windows 10 ARM64
- fixed Windows 10 ARM64 compatibility issue [#3600](https://github.com/sandboxie-plus/Sandboxie/issues/3600)
- fixed infinite loop when Gui_ConnectConsole waits for SbieSvc to quit [#4462](https://github.com/sandboxie-plus/Sandboxie/pull/4462) (thanks bot-1450)
- fixed program icon not displaying if the command path in RunCommand setting contains spaces [#4416](https://github.com/sandboxie-plus/Sandboxie/issues/4416)
- fixed template scanning not working properly [#4401](https://github.com/sandboxie-plus/Sandboxie/issues/4401)
- fixed credentials dialog not displaying when connecting to RDP server by mstsc.exe in encrypted box [#4389](https://github.com/sandboxie-plus/Sandboxie/issues/4389)
- fixed folder recovery only moving files inside that folder [#4453](https://github.com/sandboxie-plus/Sandboxie/issues/4453)
- fixed failure to query file properties causing program exceptions [#4457](https://github.com/sandboxie-plus/Sandboxie/issues/4457) (thanks lmou523)
- fixed applications crashing if IP is not defined for the domain name in DNS Filtering [#4475](https://github.com/sandboxie-plus/Sandboxie/issues/4475)
- fixed files not getting written when launched from "Run Program" menu [#4398](https://github.com/sandboxie-plus/Sandboxie/issues/4398)



## [1.15.4 / 5.70.4] - 2024-12-19

### Added
- added template for Joplin [#4402](https://github.com/sandboxie-plus/Sandboxie/pull/4402) (thanks offhub)

### Fixed
- fixed dark mode for the INI editor
- fixed deleting sandbox content [#4407](https://github.com/sandboxie-plus/Sandboxie/pull/4407) (thanks bot-1450)
- fixed "run unsandboxed" no longer working from box picker window [#4403](https://github.com/sandboxie-plus/Sandboxie/issues/4403)
- fixed Firefox tab crashes when running with `ProtectHostImages=y` enabled [#4394](https://github.com/sandboxie-plus/Sandboxie/issues/4394)
  - only default installation locations are considered; Firefox-based browsers installed outside of these locations may still crash
  - to prevent this, manually add `DontCopy=<CustomInstallPath>` for custom installation paths to your configuration
- fixed BSoD "SYSTEM_SERVICE_EXCEPTION (3b)" when opening a DLL from AlertFolder using x64dbg [#4421](https://github.com/sandboxie-plus/Sandboxie/issues/4421)
- fixed BSoD "CRITICAL_PROCESS_DIED" when terminating all sandboxed programs [#1316](https://github.com/sandboxie-plus/Sandboxie/issues/1316)
  - Note: we now terminate boxed processes individually instead of using the job object, unless "TerminateJobObject=y" is set
- fixed INI editor font selection not working after addition of the highlighting feature [#4429](https://github.com/sandboxie-plus/Sandboxie/issues/4429)
- fixed BSoD issue with 'LogMessageEvents=y'



## [1.15.3 / 5.70.3] - 2024-11-28

### Added
- improved INI editor, it now supports search (hotkey: Ctrl+F)
- added SBIE1321 to log all force process events, can be enabled with "NotifyForceProcessEnabled=y", improves [#4113](https://github.com/sandboxie-plus/Sandboxie/issues/4113)
- added custom font configuration for Sandboxie Plus UI [#4397](https://github.com/sandboxie-plus/Sandboxie/pull/4397) (thanks habatake)

### Changed
- improved support notification
- improved deletion of Sandboxie Plus leftovers [#4374](https://github.com/sandboxie-plus/Sandboxie/pull/4374)

### Fixed
- fixed SSL issues on ARM64 platform that broke updater and certificate retrieval



## [1.15.2 / 5.70.2] - 2024-11-18

### Added
- added "NetworkAdapterMAC=0,AA-BB-CC-DD-EE-FF" to set MAC address for each box (thanks Yeyixiao)
- added "DiskSerialNumber=DeviceName,1234-ABCD" to set disk serial number for an individual box (thanks Yeyixiao)
- added the ability to hide certificates in the edit box in the global settings (idea by Yeyixiao)
- added opening a program in several sandboxes at once [#4231](https://github.com/sandboxie-plus/Sandboxie/issues/4231)
- added "Description" field inside the sandbox settings [#4243](https://github.com/sandboxie-plus/Sandboxie/issues/4243)
- added "NotifyMsiInstaller=y" enabled by default to display message SBIE2194 when an MSI installer is run in a box without the recommended exemptions [#4330](https://github.com/sandboxie-plus/Sandboxie/issues/4330)
  - SBIE2194: MSI installer requires 'MsiInstallerExemptions=y' option to be set in the INI to be able to work correctly, however this option weakens the isolation.
- added option to hide installed programs [#4139](https://github.com/sandboxie-plus/Sandboxie/issues/4139)
- added hide tray icon [#4075](https://github.com/sandboxie-plus/Sandboxie/issues/4075)
- added improved trace logging filtering [#4338](https://github.com/sandboxie-plus/Sandboxie/issues/4338)
- added EventLog monitoring for SbieMessages [#4113](https://github.com/sandboxie-plus/Sandboxie/issues/4113)
  - add 'LogMessageEvents=y' to the global settings to log all Sbie events to the system event log

### Changed
- validated compatibility with Windows build 27749 and updated DynData
- when running via drag and drop, now the app's parent folder is used as working directory [#4073](https://github.com/sandboxie-plus/Sandboxie/issues/4073)
- updated to Qt 5.15.16 with OpenSSL 3.4.0 [#4370](https://github.com/sandboxie-plus/Sandboxie/pull/4370) (thanks offhub)

### Fixed
- fixed .tmp file signing during Sandboxie Plus installation or update [#2643](https://github.com/sandboxie-plus/Sandboxie/issues/2643) [#4343](https://github.com/sandboxie-plus/Sandboxie/issues/4343)
- fixed issue with DLL unloading
- fixed "Files Resource Access" granting access to excluded folders [#4007](https://github.com/sandboxie-plus/Sandboxie/issues/4007)
- fixed "Run Outside Sandbox" disappearing from the run menu if "ForceDisableAdminOnly=y" is set [#4233](https://github.com/sandboxie-plus/Sandboxie/issues/4233)
- fixed deadlock on no-op condition when renaming file or folder [#4304](https://github.com/sandboxie-plus/Sandboxie/issues/4304)
- fixed moving sandboxed files or folders [#4329](https://github.com/sandboxie-plus/Sandboxie/issues/4329)
- fixed Sandboxie causing Firefox Nightly crashes [#4183](https://github.com/sandboxie-plus/Sandboxie/issues/4183)
- "Run Sandboxed" from the quick-previewer should have only one option [#4339](https://github.com/sandboxie-plus/Sandboxie/issues/4339)



## [1.15.1 / 5.70.1] - 2024-10-29

### Changed
- validated compatibility with Windows build 27729 and updated DynData
- updated Templates.ini to grant access to the Multimedia Class Scheduler Service [#4312](https://github.com/sandboxie-plus/Sandboxie/pull/4312) (thanks offhub)
- updated to Inno Setup 6.3.3 [#4020](https://github.com/sandboxie-plus/Sandboxie/issues/4020)

### Fixed
- fixed Sandboxie crypto fails to start in red boxes
- fixed issue with breakout process when using explorer.exe



## [1.15.0 / 5.70.0] - 2024-10-19

### Added
- added new user proxy mechanism to enable user specific operations
- added support for EFS using the user proxy [#1980](https://github.com/sandboxie-plus/Sandboxie/issues/1980)
  - to enable it, add 'EnableEFS=y' to the sandbox configuration (requires an advanced supporter certificate)
- added breakout document functionality [#2741](https://github.com/sandboxie-plus/Sandboxie/issues/2741)
  - use a syntax like this 'BreakoutDocument=C:\path\*.txt' to specify path and extension
  - Security Warning: do not use paths terminated with a wildcard like 'BreakoutDocument=C:\path\*' as they will allow for execution of malicious scripts outside the sandbox!
- added mechanism to set box folder ACLs to allow only the creating user access 'LockBoxToUser=y'
- added option to keep original ACLs on sandboxed files 'UseOriginalACLs=y'
- added option 'OpenWPADEndpoint=y' [#4292](https://github.com/sandboxie-plus/Sandboxie/issues/4292)

### Changed
- improved SandboxieCrypto startup
- improved sandboxed RPCSS startup
- updated to Qt 5.15.15 with OpenSSL 3.3.2 [#4223](https://github.com/sandboxie-plus/Sandboxie/pull/4223) (thanks offhub)
- set tab orders and buddies of UI controls [#4300](https://github.com/sandboxie-plus/Sandboxie/pull/4300) (thanks gexgd0419)

### Fixed
- fixed ImDiskApp uninstall key is always written to the registry [#4282](https://github.com/sandboxie-plus/Sandboxie/issues/4282)
- FIXED SECURITY ISSUE ID-24 by adding new ACLS handling [CVE-2024-49360](https://github.com/sandboxie-plus/Sandboxie/security/advisories/GHSA-4chj-3c28-gvmp)
  - Note: set 'LockBoxToUser=y' on multi user systems



## [1.14.10 / 5.69.10] - 2024-10-03

### Added
- added ability to import encrypted archive files directly [#4255](https://github.com/sandboxie-plus/Sandboxie/issues/4255)

### Changed
- if the SbieSvc worker crashes, it can now be restarted automatically

### Fixed
- fixed issue with sandbox path entry combo boxes
- fixed proxy for GetRawInputDeviceInfoW() causes a buffer overflow [#4267](https://github.com/sandboxie-plus/Sandboxie/issues/4267) (thanks marti4d)



## [1.14.9 / 5.69.9] - 2024-09-19

### Added
- added alternative default sandbox paths to the box wizard:
  - \\??\\%SystemDrive%\\Sandbox\\%USER%\\%SANDBOX%
  - \\??\\%SystemDrive%\\Sandbox\\%SANDBOX%
  - \\??\\%SystemDrive%\\Users\\%USER%\Sandbox\\%SANDBOX%
- added Sandbox Import dialog

### Changed
- sandbox root selection in global settings is now a combo box

### Fixed
- fixed exported encrypted archive files cannot be unpacked by Sandboxie [#4229](https://github.com/sandboxie-plus/Sandboxie/issues/4229)



## [1.14.8 / 5.69.8] - 2024-09-09

### Changed
- allow users to import/export boxes with .zip files [#4200](https://github.com/sandboxie-plus/Sandboxie/pull/4200)

### Fixed
- fixed a supporter certificate issue introduced with 1.14.7



## [1.14.7 / 5.69.7] - 2024-09-05

### Added
- added "RandomRegUID" (bool) which sets Windows Product ID in the registry to a random value
- added "HideDiskSerialNumber" (bool) return random value when applications try to get disk serial number
- added option to get free 10 days evaluation certificates from the support settings page
  - the evaluation certificates are node locked to the HwID; for each HwID up to 3 certificates can be requested
- added "TerminateWhenExit" (bool, in Sandboxie-Plus.ini) to terminate all processes when SandMan exits for [#4171](https://github.com/sandboxie-plus/Sandboxie/issues/4171)
- added a question box to ask for Sandbox Import Location for [#4169](https://github.com/sandboxie-plus/Sandboxie/issues/4169)
- added UI option to configure DropConHostIntegrity
- added "HideNetworkAdapterMAC" (bool) return random value when applications try to get network adapter MAC address
- added shared template selection to the Shared Template feature in the advanced options of the New Box Wizard [#4199](https://github.com/sandboxie-plus/Sandboxie/issues/4199)
  - the number of available shared templates has been increased to 10
  - to update the names displayed in the list, simply adjust the "Tmpl.Title" setting within each template

### Fixed
- fixed and improved HideDiskSerialNumber option causes applications to crash [#4185](https://github.com/sandboxie-plus/Sandboxie/issues/4185)
- fixed encrypted proxy password was improperly formatted [#4197](https://github.com/sandboxie-plus/Sandboxie/issues/4197)
- fixed NtQueryDirectoryObject (should not return "STATUS_MORE_ENTRIES") as this is an easy sandbox detection [#4201](https://github.com/sandboxie-plus/Sandboxie/issues/4201)



## [1.14.6 / 5.69.6] - 2024-07-30

### Added
- added alias for sandboxes [#4112](https://github.com/sandboxie-plus/Sandboxie/issues/4112)

### Fixed
- fixed CustomLCID issue under Windows 7 [#4117](https://github.com/sandboxie-plus/Sandboxie/issues/4117)
- fixed settings window issue with non-advanced certificates introduced in 1.14.0
- fixed issue with API_PROCESS_EXEMPTION_CONTROL



## [1.14.5 / 5.69.5] - 2024-07-23

### Added
- added HwID display
- added language spoofing "CustomLCID=1033" [#4024](https://github.com/sandboxie-plus/Sandboxie/pull/4024) (thanks Yeyixiao)
- added option to always run the SandMan UI as admin [#4090](https://github.com/sandboxie-plus/Sandboxie/issues/4090)
- added proxy exclusion [#4036](https://github.com/sandboxie-plus/Sandboxie/issues/4036)
- added "ForceChildren=Program.exe" [#4070](https://github.com/sandboxie-plus/Sandboxie/issues/4070)
- added UI options for "ForceRestartAll" and "UseCreateToken" in OptionWindow
- added an optional context menu option to make folder/file forced quickly
  - Note: you can also use "SandMan.exe /add_force program_path" to do it

### Changed
- the certificate format can now take an explicit validity days specification, needed for gapless certificate renewal

### Fixed
- fixed multiple supporter certificate pop-ups if sandbox settings are opened [#4074](https://github.com/sandboxie-plus/Sandboxie/issues/4074)
- fixed issue with HwID-bound serial keys failing when no HwID could be obtained
- fixed issue with "UseChangeSpeed=y"
- fixed broken "HideFirmwareInfo=y" implementation
  - changed reg path to key "HKCU\\System\\SbieCustom", value: "SMBiosTable"
  - added UI options
- fixed schannel error SEC_E_SECPKG_NOT_FOUND in encrypted sandboxes [#4081](https://github.com/sandboxie-plus/Sandboxie/issues/4081)
- fixed "The name of the sandbox is too long", causing an error in Sbie2327 [#4064](https://github.com/sandboxie-plus/Sandboxie/issues/4064)
- fixed memory limit for job objects, which can now exceed 4GB [#4096](https://github.com/sandboxie-plus/Sandboxie/issues/4096)



## [1.14.4 / 5.69.4] - 2024-07-13

### Changed
- improved removal of leftovers [#4050](https://github.com/sandboxie-plus/Sandboxie/pull/4050)

### Fixed
- fixed the Start Restrictions tab layout breaking [#4045](https://github.com/sandboxie-plus/Sandboxie/issues/4045)
- fixed administrators unable to change the sandbox configuration [#4057](https://github.com/sandboxie-plus/Sandboxie/issues/4057) [#4068](https://github.com/sandboxie-plus/Sandboxie/issues/4068)



## [1.14.3 / 5.69.3] - 2024-07-01

### Changed
- updated to Qt 5.15.14 with OpenSSL 3.3.1 [#3994](https://github.com/sandboxie-plus/Sandboxie/pull/3994) (thanks offhub)

### Fixed
- fixed applications unable to launch as admin in a sandbox with "UseCreateToken/SandboxieAllGroup" when using an MSFT account [#4022](https://github.com/sandboxie-plus/Sandboxie/issues/4022)
- fixed Firefox issue with Sbie 1.14.1 and 1.14.2 [#4012](https://github.com/sandboxie-plus/Sandboxie/issues/4012)
  - rolled back the driver verifier fix added in 1.14.1
- fixed CustomChromiumFlags and --single-argument issue [#4033](https://github.com/sandboxie-plus/Sandboxie/issues/4033)
- fixed Sandboxie programs not terminating after closing programs that run as admin with UseCreateToken/SandboxieAllGroup enabled [#4030](https://github.com/sandboxie-plus/Sandboxie/issues/4030)



## [1.14.2 / 5.69.2] - 2024-06-19

### Added
- added SbieIni option to modify password-protected configurations [#3903](https://github.com/sandboxie-plus/Sandboxie/issues/3903)
  - Usage: set|append|insert|delete [/passwd:********] <section> <setting> <value>
  - Note: use /passwd without the password to have SbieIni prompt for the password on the console, this hides the password from view and prevents capture with the command line
- added checkbox for "PromptForInternetAccess" option to the New Box Wizard
- added option "HideNonSystemProcesses" to hide processes not in a sandbox from processes lists for sandboxed processes
- added option "HideSbieProcesses" to hide Sandboxie Work Process (SbieSvc, SandboxieRpcSs etc.)
- added option "HideFirmwareInfo"
  - when it is set, the programs that try getting firmware information will get false data from HKEY_CURRENT_USER\\SOFTWARE\\SandboxieHide\\FalseFirmwareValue
- added template "BlockAccessWMI" to prevent sandboxed processes from accessing system information through WMI
- added template "BlockLocalConnect" to prevent sandboxed processes from sending network packets to localhost to breakout sandbox
- added new option "AllowCoverTaskbar" for [#3975](https://github.com/sandboxie-plus/Sandboxie/issues/3975)
- added RPC Port message filter mechanism to block unsafe RDP calls via the driver [#3930](https://github.com/sandboxie-plus/Sandboxie/issues/3930)
  - Usage: "RpcPortFilter=Port,ID,Label" label is optional
- added "Job Object" Options page to collect all job object-related options

### Changed
- extended "Temp Template" to make it could delete local template section

### Fixed
- fixed security issue with the new experimental "UseCreateToken=y" mechanism
- fixed issue with "UseCreateToken=y" when using an MSFT online account
- fixed export sandbox function not including hidden files [#3980](https://github.com/sandboxie-plus/Sandboxie/issues/3980) (thanks L4cache)
- fixed Chrome printer stoppage [#3926](https://github.com/sandboxie-plus/Sandboxie/issues/3926)
  - Sandboxie will add CustomChromiumFlags=--disable-features=PrintCompositorLPAC to Chromium-based browsers command line
  - Note: Less Privileged App Container (LPAC) aren't working with Sandboxie presently
- fixed accessing relative symlinks which refer to a target that starts with a dot [#3981](https://github.com/sandboxie-plus/Sandboxie/issues/3981)
- fixed opening a sandbox's properties window via double-click in the systray context window [#3861](https://github.com/sandboxie-plus/Sandboxie/issues/3861)
- fixed delay in launching forced programs after version 1.12.9 [#3868](https://github.com/sandboxie-plus/Sandboxie/issues/3868)
  - this issue was introduced in 1.13.0 and may have affected other use cases causing various issues
- fixed issue with Misc Options list
- improved compatibility with Steam running sandboxed
- fixed compatibility issue with FakeAdminRights [#3989](https://github.com/sandboxie-plus/Sandboxie/pull/3989) (thanks offhub)



## [1.14.1 / 5.69.1] - 2024-06-06

### Added
- added "Sandboxie\All Sandboxes" SID into token with SandboxieLogon [#3191](https://github.com/sandboxie-plus/Sandboxie/issues/3191)
  - to use this feature "SandboxieAllGroup=y" must be enabled
  - Note: this fundamentally changes the mechanism Sbie uses for token creation, the new mechanism can be enabled separately with "UseCreateToken=y"
- added "EditAdminOnly=y" can now be configured per box
- added UI for CoverBoxedWindows in NewBoxWizard
- added UI option to start unsandboxed process but force child processes in SelectBoxWindow
- added option "AlertBeforeStart"
  - when it is set, a prompt pops up before launching a new program into the sandbox using "Start.exe" and checks if the program that started "Start.exe" is a Sandboxie component itself, if it is not, a warning pops up
- added option for EditAdminOnly in SetupWizard

### Changed
- split the advanced new box wizard to stretch over two pages
- reorganized box options

### Fixed
- fixed issue with proxy authentication setting
- fixed memory leak in SbieSvc
- fixed issue with inconsistent WFP option application [#3900](https://github.com/sandboxie-plus/Sandboxie/issues/3900)
- fixed resource leak in buffer hashing function
- fixed DLL name corruption when BlockInterferenceControl is enabled [#3945](https://github.com/sandboxie-plus/Sandboxie/issues/3945)
- fixed issue with driver verifier



## [1.14.0 / 5.69.0] - 2024-05-17

### Added
- added option to limit the memory of sandboxed processes and the number of processes in a single sandbox through job object (thanks Yeyixiao)
  - use "TotalMemoryLimit" (number, in bytes) to set the overall memory limit for the sandbox, and "ProcessMemoryLimit" (number, in bytes) to limit memory for individual processes
  - use "ProcessNumberLimit" (number) to set process number limit
- added ability to adjust the logic speed of sandboxed processes, including reduced fixed latency and modified single-player speed (thanks Yeyixiao)
  - Note: you can set "UseChangeSpeed=y" to configure the following options: "AddTickSpeed", "AddSleepSpeed", "AddTimerSpeed", "LowTickSpeed", "LowSleepSpeed" and "LowTimerSpeed" (integer values only)
  - Note: these options use multiples instead of adding or subtracting; the "Add" series is configured by multiplication, while the "Low" series by division
  - Note: when set to "AddSleepSpeed=0", all sleep function calls will be skipped. For example, you can bypass fixed delay code in hidden malware, reducing analysis time without affecting essential operations, which is useful for virus analysts
- added /fcp /force_children command line option to Start.exe; it allows to start a program unsandboxed but have all its children sandboxed
- added ability to force sandboxed processes to use a pre-defined SOCKS5 proxy
- added ability to intercept DNS queries so that they can be logged and/or redirected
- added support for SOCKS5 proxy authentication based on RFC1928 (thanks Deezzir)
- added test dialog UI for SOCKS5 proxy (thanks Deezzir)
- added ability to automatically remove template references that begin with "Template_Temp_"

### Changed
- validated compatibility with Windows build 26217 and updated DynData

### Fixed
- fixed an issue with an early batch of Large Supporter certificates



## [1.13.7 / 5.68.7] - 2024-05-01

### Added
- added file version information for SbieDll.dll and SbieSvc.exe in the Sandboxie Plus about dialog

### Changed
- improved checkboxes about DropAdminRights in SandMan [#3851](https://github.com/sandboxie-plus/Sandboxie/pull/3851) (thanks offhub)

### Fixed
- fixed symbolic linking of files [#3852](https://github.com/sandboxie-plus/Sandboxie/issues/3852)
- fixed issue with start agent option [#3844](https://github.com/sandboxie-plus/Sandboxie/pull/3844) (thanks offhub)
- fixed issue with Delete V2 introduced in 1.13.5



## [1.13.6 / 5.68.6] - 2024-04-21

### Added
- added "BlockInterferenceControl=y" option to prevent sandboxed processes from forcing windows on top and moving the mouse pointer (thanks Yeyixiao)
  - Note: this option may cause issues in games hence it's not recommended for gaming boxes
- added support for hard links [#3826](https://github.com/sandboxie-plus/Sandboxie/issues/3826)
- added mechanism to terminate stuck sandboxed processes from the driver
- added editable trigger list [#3742](https://github.com/sandboxie-plus/Sandboxie/issues/3742)
- added optional extension of the screenshot protection to the UI [#3739](https://github.com/sandboxie-plus/Sandboxie/issues/3739)
- added a button to edit local/custom templates [#3738](https://github.com/sandboxie-plus/Sandboxie/issues/3738)
- added adjustable resizing of the "Run Sandboxed" window [#3697](https://github.com/sandboxie-plus/Sandboxie/issues/3697)
- added Notepad++ template [#3836](https://github.com/sandboxie-plus/Sandboxie/pull/3836) (thanks offhub)

### Changed
- improved Avast template [#3824](https://github.com/sandboxie-plus/Sandboxie/pull/3824) (thanks offhub)
- renamed experimental options and marked them as such in the UI
  - "IsBlockCapture=y" -> "BlockScreenCapture=y"
  - "IsProtectScreen=>" -> "CoverBoxedWindows=y"

### Fixed
- fixed inactive apply button when changing BlockDNS or BlockPorts options [#3807](https://github.com/sandboxie-plus/Sandboxie/issues/3807)
- fixed troubleshooting wizard breaking with new Qt [#3810](https://github.com/sandboxie-plus/Sandboxie/discussions/3810)
- fixed Settings dialog now showing the correct RAM drive letter
- fixed broken updater due to missing SSL support in the latest Qt build [#3810](https://github.com/sandboxie-plus/Sandboxie/discussions/3810)
- fixed Enabling "DropAdminRights/FakeAdminRights" adds "BlockInterferePower and ForceProtectionOnMount" to the INI [#3825](https://github.com/sandboxie-plus/Sandboxie/issues/3825)
- fixed KeePass "Out of Memory" crash due to "BlockScreenCapture=y" [#3768](https://github.com/sandboxie-plus/Sandboxie/issues/3768)
- fixed Sandboxie 1.13.4 with IsBlockCapture=y not working on Windows 7 [#3769](https://github.com/sandboxie-plus/Sandboxie/issues/3769)
- fixed explorer.exe issue "FakeAdminRights=y" [#3638](https://github.com/sandboxie-plus/Sandboxie/issues/3638)
- fixed forced folder warning notification [#3569](https://github.com/sandboxie-plus/Sandboxie/issues/3569)



## [1.13.5 / 5.68.5] - 2024-04-10

### Added
- added ability to set all processes to a certain core per box [#3276](https://github.com/sandboxie-plus/Sandboxie/issues/3276)
  - set "CpuAffinityMask=0x00000001" in Sandboxie.ini, where 0x00000001 is a bit mask indicating which cores are to be used
  - only supports cores 0-31, for 32+ will be always disabled when this option is used
- added checkbox for Samba and DNS port blocking
- added Weasel template [#3806](https://github.com/sandboxie-plus/Sandboxie/pull/3806) (thanks xWTF)

### Changed
- on systems in test signing mode, Sandboxie will try outdated offsets by default
- updated to Qt 5.15.13 with latest security patches [#3694](https://github.com/sandboxie-plus/Sandboxie/pull/3694) (thanks LumitoLuma)
- moved network restrictions from general restrictions to their own tab on the network page
- improved certificate retrieval UI messages
- improved MPC-BE template [#3798](https://github.com/sandboxie-plus/Sandboxie/pull/3798) (thanks offhub)

### Fixed
 - fixed Virtualization scheme Version 2 causing extremely slow file deletion speeds [#3650](https://github.com/sandboxie-plus/Sandboxie/issues/3650)

### Removed
- removed obsolete recommendations in Templates.ini [#3802](https://github.com/sandboxie-plus/Sandboxie/pull/3802)



## [1.13.4 / 5.68.4] - 2024-03-25

### Added
- added option to prevent sandboxed processes from accessing the images of the window outside the sandbox [#1985](https://github.com/sandboxie-plus/Sandboxie/issues/1985) (thanks Yeyixiao)
  - it can be enabled with "IsBlockCapture=y"
  - see the sandbox option "Prevent sandboxed processes from using public methods to capture window images" in SandMan UI
- added "LingerExemptWnds=n" to make the lingering process monitor mechanism no longer exempt lingering processes with windows from termination
- added option 'SharedTemplate' to Box Wizard [#3737](https://github.com/sandboxie-plus/Sandboxie/pull/3737) (thanks offhub)
- added an option to force the protection of an encrypted sandbox to be enabled [#3736](https://github.com/sandboxie-plus/Sandboxie/pull/3736) (thanks Yeyixiao)
- added a menu and button/icon to suspend all processes [#3741] (https://github.com/sandboxie-plus/Sandboxie/issues/3741)

### Changed
- option "LingerLeniency=n" now also disables the 5 second grace period for freshly started lingerers [#1892](https://github.com/sandboxie-plus/Sandboxie/issues/1892)

### Fixed
- fixed issue with symlinks related to start menu folders



## [1.13.3 / 5.68.3] - 2024-03-16

### Added
- added certificate usage guide link to support page

### Fixed
- fixed issues with "IsProtectScreen=y" [3656](https://github.com/sandboxie-plus/Sandboxie/pull/3656#discussion_r1518549704)
- fixed issue with hotkeys and changed the default 'suspend all' hotkey to Shift+Alt+Pause
- fixed issue with suspended state not being updated when the global hotkey was used
- fixed issue with new ** pattern failing in some cases



## [1.13.2 / 5.68.2] - 2024-03-07

### Added
- added menu entry to restart SandMan as admin [#3581](https://github.com/sandboxie-plus/Sandboxie/issues/3581) (thanks Yeyixiao)
- added option to block taking screen capture/screenshot of sandboxed processes (thanks Yeyixiao)
  - can be enabled with "IsProtectScreen=y"
  - see the sandbox option "Prevent processes from capturing window images from sandboxed windows" in SandMan UI
- added option to prevent sandboxed processes from interfering with power operations [#3640](https://github.com/sandboxie-plus/Sandboxie/issues/3640) (thanks Yeyixiao)
  - can be enabled with "BlockInterferePower=y"
  - see the sandbox option "Prevent sandboxed processes from interfering with power operations" in SandMan UI
- added new pattern mechanism using a `**` as a placeholder to indicate an arbitrary path element not containing a `\` [1ff2867](https://github.com/sandboxie-plus/Sandboxie/commit/1ff28679b0557a642d29f1651a90a8f7fec77171)

### Changed
- reworked option for suspending all processes in SandMan (introduced in 1.13.1) [#3582](https://github.com/sandboxie-plus/Sandboxie/issues/3582#issuecomment-1969628215)

### Fixed
- fixed privacy mode, NormalFilePath and symbolic link issue [#3660](https://github.com/sandboxie-plus/Sandboxie/issues/3660)
- fixed access to recycle bin in an Application Compartment sandbox with data protection [#3665](https://github.com/sandboxie-plus/Sandboxie/issues/3665)



## [1.13.1 / 5.68.1] - 2024-02-27

### Added
- added option for suspending all processes in SandMan [#3582](https://github.com/sandboxie-plus/Sandboxie/issues/3582) (thanks Yeyixiao)
- added "On Terminate" trigger [#3584](https://github.com/sandboxie-plus/Sandboxie/issues/3584) (thanks Yeyixiao)

### Changed
- changed DynData format to add flags
- reverted the new sandbox directory structure for volumes without drive letters [#3632](https://github.com/sandboxie-plus/Sandboxie/issues/3632)
  - GUID usage can be re-enabled with "UseVolumeGuidWhenNoLetter=y"

### Fixed
- added missing checkbox for API tracing
- fixed incompatibility with Windows ARM64 Insider build 26052 and later
- fixed symlink issue [#3537](https://github.com/sandboxie-plus/Sandboxie/issues/3537#issuecomment-1954496527)
- fixed file redirection issue in an Application Compartment sandbox [#3637](https://github.com/sandboxie-plus/Sandboxie/issues/3637)
- fixed issues with compartment mode compatibility fallback
- fixed missing maximum password length check [#3639](https://github.com/sandboxie-plus/Sandboxie/issues/3639)
- fixed issue with launching executables from volumes without a drive letter in a sandbox on Windows 1803 and earlier [#3627](https://github.com/sandboxie-plus/Sandboxie/issues/3627)

### Removed
- removed UseNewSymlinkResolver setting, as the new mechanism is always used



## [1.13.0 / 5.68.0] - 2024-02-10

### Added
- added advanced API trace functionality

### Changed
- reworked SCM hooking to improve Windows 10 compatibility
- reworked offset dependent handling of undocumented Windows kernel objects
  - the required offsets can be now updated independently from the driver
  - the DynData blob is digitally signed, when in test signing mode the signature is however ignored
  - when Sandboxie encounters a yet unsupported kernel build, token based isolation is disabled to prevent system instability
  - this safety mechanism is disabled on systems participating in the Windows Insider program
  - for systems in the Insider program, the latest known offsets are tried
- reworked part of the low level code injection mechanism to add compatibility with Windows Insider build 26040 and later
- enabled CET Shadow Stack compatible flag for core Sandboxie binaries

### Fixed
- fixed incompatibility with Windows Insider build 26040 and later

### Removed
- cleaned up code and removed obsolete VC 6.0 workarounds



## [1.12.9 / 5.67.9] - 2024-02-06

### Fixed
- fixed issue with symlink resolver introduced in the previous build [#3481](https://github.com/sandboxie-plus/Sandboxie/issues/3481)



## [1.12.8 / 5.67.8] - 2024-01-31

### Added
- added Japanese language on Plus UI [#3573](https://github.com/sandboxie-plus/Sandboxie/pull/3573)

### Fixed
- fixed warning issue: `SBIE2321 Cannot manage device map: C0000034 / 11` [#2996](https://github.com/sandboxie-plus/Sandboxie/issues/2996)
- fixed issue with explorer.exe that could not run on emulate admin sandbox [#3516](https://github.com/sandboxie-plus/Sandboxie/issues/3516)
- fixed potential BSoD issue with WFP when trace logging is enabled [#2471](https://github.com/sandboxie-plus/Sandboxie/issues/2471)
- fixed issue with running programs pinned to the Run menu that did not use the same working directory [#3555](https://github.com/sandboxie-plus/Sandboxie/issues/3555)
- fixed UseNewSymlinkResolver causing applications to create both the link and the target folder [#3481](https://github.com/sandboxie-plus/Sandboxie/issues/3481)
- fixed Plus UI notification window becoming stuck when a modal dialog is displayed [#3586](https://github.com/sandboxie-plus/Sandboxie/issues/3586)



## [1.12.7 / 5.67.7] - 2024-01-10

### Fixed
- fixed "Duplicate Box Config" option not being able to keep the order of the original sandbox configuration [#3523](https://github.com/sandboxie-plus/Sandboxie/issues/3523)
- fixed "Save options as new defaults" option not appearing when "Configure Advanced Options" is enabled [#3522](https://github.com/sandboxie-plus/Sandboxie/issues/3522)
- fixed Windows Explorer issue when running in a sandbox with data protection enabled on Windows 11 [#3517](https://github.com/sandboxie-plus/Sandboxie/issues/3517)
  - the default template for privacy boxes now sets `NormalFilePath=%ProgramData%\Microsoft\*`
- fixed message boxes with MB_DEFAULT_DESKTOP_ONLY or MB_SERVICE_NOTIFICATION not being able to display title and text correctly in Security Hardened sandboxes [#3529](https://github.com/sandboxie-plus/Sandboxie/issues/3529)
- fixed issue with npm failing to run inside a Security Hardened sandbox on Windows 11 [#3505](https://github.com/sandboxie-plus/Sandboxie/issues/3505)
- fixed symlink and open path issue introduced in 1.12.6 [#3537](https://github.com/sandboxie-plus/Sandboxie/issues/3537)
  - when a volume without an associated drive letter is encountered, Sandboxie uses `\drive\{guid}` instead of `\drive\[letter]`
  - Note: if the volume is subsequently assigned a drive letter, the data under `\drive\{guid}` will be ignored!
- fixed "Run Unsandboxed" command when right-clicking shortcuts created with Sandboxie Plus [#3528](https://github.com/sandboxie-plus/Sandboxie/issues/3528)
  - Note: for the fix to take full effect, the shell integration needs to be re-applied
- fixed `Error Status: 0x0000065b (Function failed during execution)` [#3504](https://github.com/sandboxie-plus/Sandboxie/issues/3504)
- fixed Privacy Enhanced sandboxes failing with error code SBIE2204 [#3542](https://github.com/sandboxie-plus/Sandboxie/issues/3542)
- fixed OpenFilePath directories not being enumerated within their parent folders [#3519](https://github.com/sandboxie-plus/Sandboxie/issues/3519)



## [1.12.6 / 5.67.6] - 2024-01-02

### Changed
- improved behaviour of the toolbar customisation menu

### Fixed
- fixed issue introduced in 1.12.4 with Start.exe failing to run in an encrypted box [#3514](https://github.com/sandboxie-plus/Sandboxie/issues/3514)
- fixed "The directory name is invalid" when starting a process in an encrypted private box [#3475](https://github.com/sandboxie-plus/Sandboxie/issues/3475)
- fixed symbolic links created inside a sandbox not working properly [#3181](https://github.com/sandboxie-plus/Sandboxie/issues/3181)
- fixed issue with drives mounted to multiple folders or a drive letter and a folder
- fixed issue with file paths when using sandboxes with relocated root (e.g. to an ImDisk volume) [#3506](https://github.com/sandboxie-plus/Sandboxie/issues/3506)
- fixed issue with explorer.exe on Windows 11 when using "SysCallLockDown=y" [#3516](https://github.com/sandboxie-plus/Sandboxie/issues/3516)
- fixed SandMan not showing icons of processes located on an ImDisk volume



## [1.12.5 / 5.67.5] - 2023-12-19

### Fixed
- fixed bug with Chromium-based browsers affecting "--type=crashpad-handler" instances [#post-3177139](https://www.wilderssecurity.com/threads/sandboxie-plus-1-12-5.453131/#post-3177139)



## [1.12.4 / 5.67.4] - 2023-12-18

### Added
- added the display of date and time in the Sbie Messages tab [#3429](https://github.com/sandboxie-plus/Sandboxie/issues/3429)

### Changed
- without an active supporter certificate, automatic updates are no longer available for the stable channel
  - the automatic updater will still notify about new stable releases and the user will be guided to the download page to download the latest installer manually
- the clean-up button in SandMan UI is now enabled even when not connected to the Sandboxie core components
- the box creation wizard now allows to create encrypted sandboxes based on any other box type

### Fixed
- fixed running sandboxed processes located in an ImDisk volume [#3472](https://github.com/sandboxie-plus/Sandboxie/discussions/3472)
- fixed sample 634d066fd4f9a8b201a3ddf346e880be unable to be terminated on Windows 7 x64 [#3482](https://github.com/sandboxie-plus/Sandboxie/issues/3482)
- fixed UseNewSymlinkResolver causing applications to create both the link and the target folder [#3481](https://github.com/sandboxie-plus/Sandboxie/issues/3481)
- fixed issue with sandbox renaming that broke the group hierarchy [#3430](https://github.com/sandboxie-plus/Sandboxie/issues/3430)
- fixed encrypted sandbox with red box preset blocking access to its root directories [#3475](https://github.com/sandboxie-plus/Sandboxie/issues/3475)
- fixed SandMan crash issue introduced in 1.12.0 [#3492](https://github.com/sandboxie-plus/Sandboxie/issues/3492)



## [1.12.3 / 5.67.3] - 2023-12-02

### Added
- added template providing useful exclusions for confidential boxes

### Fixed
- FIXED SECURITY ISSUE ID-23: SeManageVolumePrivilege is now blocked, as it allowed to read MFT data (thanks Diversenok)
- fixed program launch when forcing processes into a confidential box [#3173](https://github.com/sandboxie-plus/Sandboxie/issues/3173)



## [1.12.2 / 5.67.2] - 2023-11-28

### Added
- added options dialog when exporting a box [#3409](https://github.com/sandboxie-plus/Sandboxie/issues/3409)

### Changed
- moved process info retrieval to SbieSvc, resolves some information not being available in compartment type boxes when SandMan does not run as admin
- moved Process Suspend/Resume to SbieSvc [#3156](https://github.com/sandboxie-plus/Sandboxie/issues/3156)

### Fixed
- fixed issue with Microsoft Edge when using AutoDelete option [#post-3173507](https://www.wilderssecurity.com/threads/sandboxie-plus-v1-12-1-pre-release.452939/#post-3173507)
- fixed warning issue with Acrobat Reader: `SBIE2205 Service not implemented: CredEnumerateA` [#issuecomment-1826280016](https://github.com/sandboxie-plus/Sandboxie/issues/3441#issuecomment-1826280016)
- fixed UNEXPECTED_KERNEL_MODE_TRAP BSoD when opening any web link from sandboxed Microsoft 365 app (e.g. Outlook, Word) [#3427](https://github.com/sandboxie-plus/Sandboxie/issues/3427)
- fixed issue with force process warning message
- fixed online updater not respecting portable mode [#3406](https://github.com/sandboxie-plus/Sandboxie/issues/3406)
- fixed snapshot feature not working on encrypted boxes [#3439](https://github.com/sandboxie-plus/Sandboxie/issues/3439)



## [1.12.1 / 5.67.1] - 2023-11-23

### Changed
- improved open URL dialog [#3401](https://github.com/sandboxie-plus/Sandboxie/issues/3401)
- improved suspended process detection

### Fixed
- fixed issue with hotkey to bring SandMan always-on-top
- fixed issue with ThreadSuspendCount failing for already terminated threads [25054d0](https://github.com/sandboxie-plus/Sandboxie/commit/25054d0b2bd34c12471eefdf6ba9550e50ef02e5) [#3375](https://github.com/sandboxie-plus/Sandboxie/issues/3375)
- fixed message text [#3408](https://github.com/sandboxie-plus/Sandboxie/issues/3408)
- fixed warning issue with Firefox 120.0: `SBIE2205 Service not implemented: CredWriteA` [#3441](https://github.com/sandboxie-plus/Sandboxie/issues/3441)
- fixed warning issue with Firefox 120.0: `SBIE2205 Service not implemented: CredReadA` [#3453](https://github.com/sandboxie-plus/Sandboxie/issues/3453)
- fixed outdated Chromium paths [#3436](https://github.com/sandboxie-plus/Sandboxie/pull/3436)



## [1.12.0 / 5.67.0] - 2023-10-25

### Added
- added mechanism to automatically set USB drives as forced folders (requires a supporter certificate)
- added troubleshooting script for parental controls [#3318](https://github.com/sandboxie-plus/Sandboxie/issues/3318)
- started German translation of the troubleshooting scripts ...\SandboxiePlus\SandMan\Troubleshooting\lang_de.json [#3293](https://github.com/sandboxie-plus/Sandboxie/issues/3293)
- added "get_cert SBIEX-XXXXX-XXXXX-XXXXX-XXXXX" command to UpdUtil.exe allowing to receive a certificate by serial number using command line
- added mechanism to revoke leaked or refunded certificates
- added new global hotkey to bring SandMan in front as top most ALT+Break [#3320](https://github.com/sandboxie-plus/Sandboxie/issues/3320)
- added option to exclude specific boxes from 'Terminate all processes' [#3108](https://github.com/sandboxie-plus/Sandboxie/issues/3108)
  - Note: press the panic button hotkey 3 times with less than 1 second between clicks to Terminate All without exceptions
- added customisable global hotkey that toggles "pause forced programs" [#2441](https://github.com/sandboxie-plus/Sandboxie/issues/2441)
- added warning to prevent broad "forced folder" settings [#650](https://github.com/sandboxie-plus/Sandboxie/issues/650)
- added CheckExpectFile function to Sandboxie Plus [#768](https://github.com/sandboxie-plus/Sandboxie/issues/768)

### Changed
- improved suspend process handling [#3375](https://github.com/sandboxie-plus/Sandboxie/issues/3375)
- improved handling of issue reports
- updated reminder schedule

### Fixed
- fixed issue with auto updater not offering version updates
- fixed issue with new symlink handling code [#3340](https://github.com/sandboxie-plus/Sandboxie/issues/3340)
- fixed issue with Scm_StartServiceCtrlDispatcherX not behaving correctly when not run as service [#1246](https://github.com/sandboxie-plus/Sandboxie/issues/1246) [#3297](https://github.com/sandboxie-plus/Sandboxie/issues/3297)
- fixed issue with configuring the original folder of a symbolic link created using mklink to OpenPipePath [#3207](https://github.com/sandboxie-plus/Sandboxie/issues/3207)

### Removed
- removed obsolete /nosbiectrl switch [#3391](https://github.com/sandboxie-plus/Sandboxie/issues/3391)



## [1.11.4 / 5.66.4] - 2023-10-06

### Changed
- improved behaviour with Lock All Encrypted Boxes option [#3350](https://github.com/sandboxie-plus/Sandboxie/issues/3350)
- fixed typo: 'NoRestartOnPAC' option becomes 'NoRestartOnPCA' [0e175ee](https://github.com/sandboxie-plus/Sandboxie/commit/0e175eedfde50198a3fa7bdef3a91fdbad5f5226)

### Fixed
- fixed issue with unmounting protected images [#3347](https://github.com/sandboxie-plus/Sandboxie/issues/3347)
- fixed issue with highlighting not being able to be turned off in the Sbie Messages tab [#3338](https://github.com/sandboxie-plus/Sandboxie/issues/3338)
- fixed issue with programs installed in the sandbox not being displayed via Run from Start Menu [#3334](https://github.com/sandboxie-plus/Sandboxie/issues/3334)
- fixed issue with NtQueryDirectoryObject [#3310](https://github.com/sandboxie-plus/Sandboxie/issues/3310)
- fixed some GUI functions using the wrong box path if the FileRootPath value starts with Volume{GUID} [#3345](https://github.com/sandboxie-plus/Sandboxie/issues/3345)
- fixed programs not running when they are kept in RAM [#3349](https://github.com/sandboxie-plus/Sandboxie/issues/3349)
- fixed Process Restrictions toggle not working correctly [#3355](https://github.com/sandboxie-plus/Sandboxie/issues/3355)



## [1.11.3 / 5.66.3] - 2023-09-27

### Added
- added container header backup/restore options to the Sandbox Options window [#post-3165085](https://www.wilderssecurity.com/threads/sandboxie-plus-v1-11-3.452487/#post-3165085)

### Changed
- updated to 7-Zip 23.01 [4ee1464](https://github.com/sandboxie-plus/Sandboxie/commit/4ee146430f70c91917fbcbfb77909b5b0b84a78c)

### Fixed
- fixed incorrect text display when changing the password of encrypted boxes or when exporting encrypted boxes [#3296](https://github.com/sandboxie-plus/Sandboxie/pull/3296)
- fixed image files not being created as sparse files



## [1.11.2 / 5.66.2] - 2023-09-09

### Added
- added update warning if a personal certificate expires
- added an option to terminate the UI by clicking the close button [#3253](https://github.com/sandboxie-plus/Sandboxie/issues/3253)
- added an option to restore a Sandboxie window which has been minimized to the system tray with a single click [#3251](https://github.com/sandboxie-plus/Sandboxie/issues/3251)
- added an option to minimize Sandboxie to the system tray by clicking minimize button [#3252](https://github.com/sandboxie-plus/Sandboxie/issues/3252)
- added an independent desktop integration setting [#3246](https://github.com/sandboxie-plus/Sandboxie/issues/3246)
- added template preset for AdGuard Browser Assistant [#3283](https://github.com/sandboxie-plus/Sandboxie/pull/3283)

### Changed
- moved tray options to their own tab
- replaced some graphics with better compressed ones (thanks idealths) [1af82bb](https://github.com/sandboxie-plus/Sandboxie/commit/1af82bb39643e7470dd4839bf3cebe8a4acf9d06)
- changed the /mount_protected command line switch to be checked before the /mount command line switch [#3289](https://github.com/sandboxie-plus/Sandboxie/pull/3289)

### Fixed
- fixed subscription certificate recognition issue
- fixed logo cut-off in the About window [#3249](https://github.com/sandboxie-plus/Sandboxie/issues/3249)
- fixed issue with file recovery when using a RAM drive [d82b62e](https://github.com/sandboxie-plus/Sandboxie/commit/d82b62ee78d865e21005b9b81dfa9dac9f524b90)



## [1.11.1 / 5.66.1] - 2023-08-31

### Added
- added 'RamDiskLetter=R:\' option allowing to mount the RAM drive root to a drive letter [938e0a8](https://github.com/sandboxie-plus/Sandboxie/commit/938e0a8c8d88e3780ece674c6702654d0b4e6ddc)

### Changed
- changed the new option layout to be the default for non-vintage views (can be changed back in the settings) [94c3f5e](https://github.com/sandboxie-plus/Sandboxie/commit/94c3f5e35bf9e7c993557f2c9d4e6e5129e9d1df)

### Fixed
- fixed issue when re-creating a RAM sandbox junction [2542351](https://github.com/sandboxie-plus/Sandboxie/commit/254235136fa8b74ad147f03b646d4015208c14be)
- fixed Sandboxie logo scaling during the setup wizard [#3227](https://github.com/sandboxie-plus/Sandboxie/issues/3227)
- fixed text cut-off in box creation wizard [#3226](https://github.com/sandboxie-plus/Sandboxie/issues/3226)
- fixed Windows 7 compatibility issue with ImBox.exe [1f0b2b7](https://github.com/sandboxie-plus/Sandboxie/commit/1f0b2b71ba47436252fd55eece2c3624085b46dc)
- fixed a bug where InjectDll/InjectDll64 settings were not correctly added to the sandbox configuration [#3254](https://github.com/sandboxie-plus/Sandboxie/pull/3254)
- fixed issue with 'UseNewSymlinkResolver=y' [01a2670](https://github.com/sandboxie-plus/Sandboxie/commit/01a2670b9cc6f00bdc81b990e0c75c2688fd54fd)
- fixed SandMan crash in Vintage View mode [#3264](https://github.com/sandboxie-plus/Sandboxie/issues/3264)
- fixed pinning of more than one shortcut that points to the same file [#3259](https://github.com/sandboxie-plus/Sandboxie/issues/3259)



## [1.11.0 / 5.66.0] - 2023-08-25

### Added
- added ImDisk driver which enables creation of sandboxes in a RAM drive
- added Encrypted Sandbox support; this creates confidential boxes that do not leak data to the host PC
  - using the ImDisk driver and a new ImBox component featuring the cryptographic implementation from [DiskCryptor](https://diskcryptor.org/) the sandbox root folder is stored in an encrypted container file
  - using the SbieDrv to prevent processes not belonging to the sandbox from accessing an encrypted sandbox's root folder
  - with the 'ConfidentialBox=y' option the host process read access to sandboxed processes is blocked
- added certificate info to the About dialog
- added support for a more flexible certificate style
- added option for business customers to retrieve hardware-bound certificates from a serial number
- added option to upgrade existing certificates using an upgrade serial number

### Changed
- improved online updater code
- replaced drop-down list with radio buttons in the box creation wizard [#1381](https://github.com/sandboxie-plus/Sandboxie/issues/1381)

### Fixed
- fixed symbolic links created inside a sandbox not working properly [#3181](https://github.com/sandboxie-plus/Sandboxie/issues/3181)
- fixed text cut-off issues in Plus UI pop-ups [#3195](https://github.com/sandboxie-plus/Sandboxie/issues/3195)



## [1.10.5 / 5.65.5] - 2023-08-12

### Changed
- submenus don't close on mouse-leave (thanks typpos) [#2963](https://github.com/sandboxie-plus/Sandboxie/issues/2963)

### Fixed
- fixed verification of business certificates



## [1.10.4 / 5.65.4] - 2023-08-11

### Fixed
- fixed Sandboxie-Plus-x64-v1.10.3 crash on startup [#3174](https://github.com/sandboxie-plus/Sandboxie/issues/3174)
- fixed issue with untranslated buttons in all wizards [#3133](https://github.com/sandboxie-plus/Sandboxie/issues/3133)



## [1.10.3 / 5.65.3] - 2023-08-06

### Added
- added support for URL shortcut files in Run Menu [#3151](https://github.com/sandboxie-plus/Sandboxie/issues/3151)
- added workaround for NtQueryObject locking up under exotic circumstances; to enable, use 'UseDriverObjLookup=y'
- Add-Ons Manager: added tooltip to version column with maintainer information [#3167](https://github.com/sandboxie-plus/Sandboxie/issues/3167)
- added mechanism to open websites for add-ons [#3166](https://github.com/sandboxie-plus/Sandboxie/issues/3166)

### Changed
- improved business certificate handling, added usage count and machine-bound options

### Fixed
- fixed issues with pinned shortcuts
- fixed Process Suspend/Resume context menu [#3156](https://github.com/sandboxie-plus/Sandboxie/issues/3156)
- fixed issues with Qt-based installers [#2493](https://github.com/sandboxie-plus/Sandboxie/issues/2493) [#3153](https://github.com/sandboxie-plus/Sandboxie/issues/3153)



## [1.10.2 / 5.65.2] - 2023-07-31

### Added
- re-added option to suspend sandboxed processes [#3126](https://github.com/sandboxie-plus/Sandboxie/issues/3126)

### Changed
- changed format of the add-on data [#3135](https://github.com/sandboxie-plus/Sandboxie/issues/3135)
  - all users coming from versions 1.10.0 and 1.10.1 will need to reinstall the components in the Add-On Manager
- "OpenClipboard=n" now also denies writes to clipboard [#1367](https://github.com/sandboxie-plus/Sandboxie/issues/1367)

### Fixed
- fixed cross-renaming of directories
- fixed auto-scroll not working [#393](https://github.com/sandboxie-plus/Sandboxie/issues/393)
- fixed UI issue with box removal protection [#3104](https://github.com/sandboxie-plus/Sandboxie/issues/3104)
- fixed issue with link argument handling [#2969](https://github.com/sandboxie-plus/Sandboxie/issues/2969)
- fixed IPC issue introduced in 1.10.1 [#3132](https://github.com/sandboxie-plus/Sandboxie/issues/3132) [#3134](https://github.com/sandboxie-plus/Sandboxie/issues/3134)
- fixed issue with pinned run entry icons
- fixed UGlobalHotkey library not being compatible with Qt6

### Removed
- removed hardcoded support for LogAPI library
  - use the Add-On Manager and DLL injection settings



## [1.10.1 / 5.65.1] - 2023-07-24

### Added
- added UI option to select a custom text editor to open Sandboxie.ini [#3116](https://github.com/sandboxie-plus/Sandboxie/issues/3116)
- added separate protection against box removal and content deletion [#3104](https://github.com/sandboxie-plus/Sandboxie/issues/3104)
- added "auto scroll" feature in the Trace Log tab [#393](https://github.com/sandboxie-plus/Sandboxie/issues/393)

### Changed
- reworked handling of NT object handles
- "OpenClipboard=n" is also implemented in user mode now, thus enabling it for compartment boxes as well
- changed Delete V2 scheme to use drive letters in FilePaths.dat (backwards-compatibility with NT paths remains) [#3053](https://github.com/sandboxie-plus/Sandboxie/issues/3053)
- improved robustness of snapshot merging [#3017](https://github.com/sandboxie-plus/Sandboxie/issues/3017)

### Fixed
- fixed "Disable Security Isolation" causing a game to stop playing audio [#2893](https://github.com/sandboxie-plus/Sandboxie/issues/2893)
- fixed NtQueryDirectoryObject not implemented [#2734](https://github.com/sandboxie-plus/Sandboxie/issues/2734)
- fixed issue with working directory for Run Menu entries
- fixed improper global symlink in sandboxed namespace [#3112](https://github.com/sandboxie-plus/Sandboxie/issues/3112)
- fixed 'Add-On already installed!' error when clicking 'Show Stack Trace' [#3114](https://github.com/sandboxie-plus/Sandboxie/issues/3114)
- fixed existing BoxNameTitle=process.exe,- removed when toggling other options [#3106](https://github.com/sandboxie-plus/Sandboxie/issues/3106)
- fixed asynchronously assigned PCA job not being properly detected [#1919](https://github.com/sandboxie-plus/Sandboxie/issues/1919)
- fixed incompatibility with first Windows 10 release [#3117](https://github.com/sandboxie-plus/Sandboxie/issues/3117)
- fixed remove sandbox only deletes the contents of the sandbox when an application is running in the sandbox [#3118](https://github.com/sandboxie-plus/Sandboxie/issues/3118)
- fixed crash issue with the script engine not terminating properly [#3120](https://github.com/sandboxie-plus/Sandboxie/issues/3120)
- fixed ImDisk under Sandboxie supervision causes SBIE2337 and sometimes BSoD [#1092](https://github.com/sandboxie-plus/Sandboxie/issues/1092)
- fixed snapshots not merging duplicate directory junctions [#3016](https://github.com/sandboxie-plus/Sandboxie/issues/3016)
- fixed snapshot-related issue when using Delete V2 rename functionality
- fixed issue with Delete V2 when using network shares
- fixed issue with accessing drive roots when using "UseVolumeSerialNumbers=y"
- fixed remove snapshot resurrects deleted files when using Delete V2 [#3015](https://github.com/sandboxie-plus/Sandboxie/issues/3015)

### Removed
- removed template support for Internet Download Manager [#991](https://github.com/sandboxie-plus/Sandboxie/issues/991#issuecomment-1646582375)



## [1.10.0 / 5.65.0] - 2023-07-12

### Added
- added box scripting engine to make SandMan more flexible
- added scriptable troubleshooting wizard [#1875](https://github.com/sandboxie-plus/Sandboxie/issues/1875)
- added Add-On Manager which helps to install additional and third-party components, available add-ons:
  - [ImDisk Toolkit](https://sourceforge.net/projects/imdisk-toolkit/) - used to create RAM drives and other virtual drives
  - [V4 Script Debugger](https://github.com/DavidXanatos/NeoScriptTools) - used to debug troubleshooting scripts
  - [Microsoft Debug Help Library](https://learn.microsoft.com/en-us/windows/win32/debug/debug-help-library) - used for the stack trace feature introduced in 1.9.6
  - [signcheck.exe](https://learn.microsoft.com/en-us/sysinternals/downloads/sigcheck) - used to scan files on VirusTotal before recovering them
  - [SbieHide.dll](https://github.com/VeroFess/SbieHide) - a third-party DLL to hide SbieDll.dll
  - [LogAPI.dll](https://bsa.isoftware.nl/) - an API logging library used for Buster Sandbox Analyzer
- added option to set the update interval to 1, 7, 14 or 30 days
- added `What's new in Sandboxie Plus` dialog in SbieCtrl.exe to highlight the new features of the Plus UI
  - Note: this is shown after the installation of Sandboxie Classic
- added "fixdacls" command to KmdUtil.exe, it repairs broken DACL entries on the Sandboxie folder to fix issues where SbieDll.dll fails to load
- added option to hide Sandboxie's own processes [#3054](https://github.com/sandboxie-plus/Sandboxie/issues/3054)
- added functionality to cache Sandboxie messages within the Plus UI [#2920](https://github.com/sandboxie-plus/Sandboxie/issues/2920)
- added button to invoke troubleshooting wizard directly from the SBIE message pop-up

### Changed
- the setup wizard now has a dedicated update configuration page
  - Note: this page will be shown once for all users who do not have updates enabled
- split the support page into Sandboxie Support and Sandboxie Updater tabs
- when the troubleshooting.7z file is available, the script engine will be used to match compatibility templates
  - Note: this allows a better granularity in template selection by using the AppCompatibility.js script
- reworked low-level code injection mechanism to improve flexibility and debugging
  - Note: the main injection detour code is now written in C instead of Assembler and can properly report SbieDll.dll loading errors as SBIE2181
- improved session agent startup to be more flexible
- improved SBIEMSG help handling, the link now contains message details allowing to point to a more exact document (if available)
- updated certificate validation code

### Fixed
- fixed uninstall issue in the Sandboxie Classic installer [d1863ff](https://github.com/sandboxie-plus/Sandboxie/commit/d1863ffadfe105c695de71c9e841c2fd568116fe)
- added workaround for Chrome not starting on Windows 11 with KB5027231 [#3040](https://github.com/sandboxie-plus/Sandboxie/issues/3040)
- improved compatibility with procmon/stack traces for debug builds
- fixed issue with non-standard command lines
- fixed online updater checking in daily instead of weekly intervals

### Removed
- cleaned up duplicate code (thanks lmou523) [#3067](https://github.com/sandboxie-plus/Sandboxie/pull/3067)



## [1.9.8 / 5.64.8] - 2023-06-21

### Changed
- improved uninstall process in the Sandboxie Classic installer (thanks sredna) [#3044](https://github.com/sandboxie-plus/Sandboxie/pull/3044)

### Fixed
- fixed a link error when the path was created with a symbolic link (thanks lmou523) [#3038](https://github.com/sandboxie-plus/Sandboxie/pull/3038)
- fixed recovery window focus after file overwrite dialog [#3048](https://github.com/sandboxie-plus/Sandboxie/issues/3048)
- fixed Sandboxie Plus crash with exception code c0000005 [#3024](https://github.com/sandboxie-plus/Sandboxie/issues/3024)



## [1.9.7 / 5.64.7] - 2023-06-09

### Added
- added configurable toolbar items (thanks typpos) [#2961](https://github.com/sandboxie-plus/Sandboxie/pull/2961)
- added new icons for Plus UI (thanks typpos) [#3010](https://github.com/sandboxie-plus/Sandboxie/pull/3010) [#3011](https://github.com/sandboxie-plus/Sandboxie/pull/3011)

### Changed
- minor update to the BlockSoftwareUpdaters template (thanks APMichael) [#2991](https://github.com/sandboxie-plus/Sandboxie/pull/2991)

### Fixed
- fixed empty lines when using "Copy Panel" in Plus UI [#2995](https://github.com/sandboxie-plus/Sandboxie/issues/2995)
- fixed Plus installer not honouring IniPath value when updating the current installed version (thanks offhub) [#2994](https://github.com/sandboxie-plus/Sandboxie/issues/2994)
- fixed timestamp on crash dumps
- fixed Firefox 114 crashes in Security Hardened boxes, if start restrictions are enabled (thanks offhub) [#3019](https://github.com/sandboxie-plus/Sandboxie/issues/3019)
- fixed a bug when there is no GUI proxy (thanks lmou523) [#3020](https://github.com/sandboxie-plus/Sandboxie/pull/3020)



## [1.9.6 / 5.64.6] - 2023-05-30

### Added
- added full stack trace to all trace messages
  - activating the Trace Log tab also turns on the Keep Terminated feature by default [#2988](https://github.com/sandboxie-plus/Sandboxie/issues/2988#issuecomment-1567787776)
- added option to launch the default notepad editor as non-admin [#2987](https://github.com/sandboxie-plus/Sandboxie/issues/2987)

### Fixed
- fixed an issue with token manipulation in the SbieDrv driver
- fixed "Reset all GUI options" not resetting all GUI sections as expected [#2967](https://github.com/sandboxie-plus/Sandboxie/issues/2967)
- fixed sbie:// links below the Box Type presets [#2959](https://github.com/sandboxie-plus/Sandboxie/issues/2959#issuecomment-1565264161)
- fixed "Reset all GUI options" causing all sandbox names to disappear [#2972](https://github.com/sandboxie-plus/Sandboxie/issues/2972)
- fixed A game can't be launched properly from "Run from Start Menu" [#2969](https://github.com/sandboxie-plus/Sandboxie/issues/2969)
- fixed drag and drop issue with Microsoft Excel data grid [9455e96](https://github.com/sandboxie-plus/Sandboxie/commit/9455e96a699cbc665f791e191f2a13bb40783ab0)
  - additional feedback for other drag and drop scenarios can be provided in [#856](https://github.com/sandboxie-plus/Sandboxie/issues/856)
- fixed regression: DLL loading problem (Entry Point Not Found) [#2980](https://github.com/sandboxie-plus/Sandboxie/issues/2980)
- fixed Sandboxie not marking deleted files or registry keys while virtualization scheme v2 is active (1.9.4/1.9.5) [#2984](https://github.com/sandboxie-plus/Sandboxie/issues/2984)
- fixed SandMan: Timestamp of the Sandboxie.ini [#2985](https://github.com/sandboxie-plus/Sandboxie/issues/2985)
- fixed crash after pressing the button "Show NT Object Tree" several times (Plus UI) [#2943](https://github.com/sandboxie-plus/Sandboxie/issues/2943)



## [1.9.5 / 5.64.5] - 2023-05-26

### Added
- added Turn SBIE message IDs into clickable links [#2953](https://github.com/sandboxie-plus/Sandboxie/issues/2953)
- added a limit to the number of identical log messages [#2856](https://github.com/sandboxie-plus/Sandboxie/issues/2856)

### Fixed
- fixed sbie:// links not working properly [#2959](https://github.com/sandboxie-plus/Sandboxie/issues/2959)
- fixed Sbie Messages, Trace Log, Recovery Log tabs should never hide some columns [#2940](https://github.com/sandboxie-plus/Sandboxie/issues/2940)
- fixed the RegisterDeviceNotificationW function DBT_DEVTYP_DEVICEINTERFACE [#2129](https://github.com/sandboxie-plus/Sandboxie/discussions/2129) [#1975](https://github.com/sandboxie-plus/Sandboxie/issues/1975)
- fixed a BSoD issue likely introduced in 1.9.4 (reported by 7starsseeker) [#2958](https://github.com/sandboxie-plus/Sandboxie/issues/2958)



## [1.9.4 / 5.64.4] - 2023-05-24

### Added
- added more documentation links to the Plus UI
- added tray menu option to dismiss a pending update notification
- added Pin/Favourite files to Tray [#2913](https://github.com/sandboxie-plus/Sandboxie/issues/2913)

### Changed
- improved compatibility template for Privacy Enhanced box types (thanks offhub) [#2899](https://github.com/sandboxie-plus/Sandboxie/pull/2899)
- improved support page in settings and reminder [#2896](https://github.com/sandboxie-plus/Sandboxie/issues/2896)
- improved signature error message [#2931](https://github.com/sandboxie-plus/Sandboxie/issues/2931)
- changed Don't show "No Inet" when exceptions exist [#2919](https://github.com/sandboxie-plus/Sandboxie/issues/2919)

### Fixed
- fixed Qt6 issues in ARM64 build
- fixed delete V2 bug when using box mounts without a drive letter
- fixed icon overlay issue with high DPI scaling
- fixed behaviour on multiple selection (thanks okrc) [#2903](https://github.com/sandboxie-plus/Sandboxie/pull/2903)
- fixed issue with default box grouping (thanks okrc) [#2910](https://github.com/sandboxie-plus/Sandboxie/pull/2910)
- fixed issue with sandbox renaming [#2912](https://github.com/sandboxie-plus/Sandboxie/issues/2912)
- fixed the checkbox for Open System Protected Storage appearing unchecked [#2866](https://github.com/sandboxie-plus/Sandboxie/issues/2866)
- fixed Firewall Rules' lack of colour contrast making text hard to read [#2900](https://github.com/sandboxie-plus/Sandboxie/issues/2900)
- fixed RecoverFolder shows GUID instead of folder name [#2918](https://github.com/sandboxie-plus/Sandboxie/issues/2918)
- fixed hourglass icon overlay gets stuck in the system tray when operation is stopped [#2869](https://github.com/sandboxie-plus/Sandboxie/issues/2869)
- fixed File Panel doesn't allow to adjust columns size in a permanent way [#2930](https://github.com/sandboxie-plus/Sandboxie/issues/2930)
- fixed renaming a box with sandboxed run entries can break those entries [#2921](https://github.com/sandboxie-plus/Sandboxie/issues/2921)
- fixed WFP not enabled after Setup Wizard and other issues [#2915](https://github.com/sandboxie-plus/Sandboxie/issues/2915)
- fixed Name column in the sandbox view should never be hidden [#2933](https://github.com/sandboxie-plus/Sandboxie/issues/2933)
- fixed File Panel does not share the right-click options provided in the sandbox view columns [#2934](https://github.com/sandboxie-plus/Sandboxie/issues/2934)
- fixed Checkboxes issue of NetworkEnableWFP and EnableObjectFiltering settings [#2935](https://github.com/sandboxie-plus/Sandboxie/issues/2935)
- fixed Unquoted service path [#537](https://github.com/sandboxie-plus/Sandboxie/issues/537)
- fixed Running the Insert chart in Microsoft Word in the sandbox fails [#2863](https://github.com/sandboxie-plus/Sandboxie/issues/2863)
- fixed An error occurred in the switch sandbox type preset configuration [#2941](https://github.com/sandboxie-plus/Sandboxie/issues/2941)
- fixed Unable to open Microsoft Excel (thanks lmou523) [#2890](https://github.com/sandboxie-plus/Sandboxie/issues/2890)



## [1.9.3 / 5.64.3] - 2023-05-08

### Added
- added global setting to disable overlay icons
- added ability to specify Sandboxie.ini location in registry
  - open "HKLM\SYSTEM\CurrentControlSet\Services\SbieDrv" and set "IniPath" [#2837](https://github.com/sandboxie-plus/Sandboxie/issues/2837)
  - use a REG_SZ string for the path, like "\\??\C:\my_path\my_sandboxie.ini"

### Changed
- improved handling of DLL injection failure
- updated Polish translation (thanks to user 7zip)

### Fixed
- fixed issue with command lines [#2858](https://github.com/sandboxie-plus/Sandboxie/issues/2858)
- fixed issue with always on top in the recovery window [#2885](https://github.com/sandboxie-plus/Sandboxie/issues/2885)



## [1.9.2 / 5.64.2] - 2023-04-24

### Added
- added box presets menu option to toggle 'DisableForceRules=y' (thanks offhub) [#2851](https://github.com/sandboxie-plus/Sandboxie/pull/2851)

### Fixed
- fixed issue with SBIE1305 message
- fixed encoding issue with Korean translation [#2833](https://github.com/sandboxie-plus/Sandboxie/issues/2833)



## [1.9.1 / 5.64.1] - 2023-04-23

### Added
- added option to disable all force rules of a given sandbox [#2797](https://github.com/sandboxie-plus/Sandboxie/issues/2797)

### Changed
- reworked configuration storage for box grouping

### Fixed
- fixed system check in Classic installer [#2812](https://github.com/sandboxie-plus/Sandboxie/pull/2812)
- fixed memory corruption issue with Normal[File/Key]Path [#2588](https://github.com/sandboxie-plus/Sandboxie/issues/2588)
- fixed DPI scaling in the snapshot manager window [#782](https://github.com/sandboxie-plus/Sandboxie/issues/782)
- fixed issue with arm64 DialogProc hook [#2838](https://github.com/sandboxie-plus/Sandboxie/issues/2838)
- fixed Qt6 compatibility issue with 7-Zip file system implementation [#2681](https://github.com/sandboxie-plus/Sandboxie/issues/2681)
- fixed issue with TLS support using Qt6 [#2682](https://github.com/sandboxie-plus/Sandboxie/issues/2682)
- added template preset for Spotify [#2673](https://github.com/sandboxie-plus/Sandboxie/issues/2673)
- added missing localisation to finder [#2845](https://github.com/sandboxie-plus/Sandboxie/issues/2845)



## [1.9.0 / 5.64.0] - 2023-04-17

### Added
- added local template editor to the global settings window
- added hidden message list
- added option to prevent processes located outside the sandbox from loading boxed DLLs
  - to enable it, use "ProtectHostImages=y"
- added option to block box intern programs but not box external ones
- added SbieLogon option to the new box wizard [#2823](https://github.com/sandboxie-plus/Sandboxie/issues/2823)
- added a few UI debug options [#2816](https://github.com/sandboxie-plus/Sandboxie/issues/2816)

### Changed
- Run Menu entries now can have custom icons
- the init edit page will automatically switch to edit when the user changes something
- improved change handling in the global settings window
- reorganized global options

### Fixed
- fixed issue with group renaming in the SandMan UI [#2804](https://github.com/sandboxie-plus/Sandboxie/issues/2804)



## [1.8.4 / 5.63.4] - 2023-04-07

### Added
- added installer icon [#2795](https://github.com/sandboxie-plus/Sandboxie/issues/2795)
- added token type indicator to process list

### Fixed
- fixed compatibility issue with Microsoft Edge 112.x
- fixed updater issue [#2790](https://github.com/sandboxie-plus/Sandboxie/issues/2790)
- fixed box naming issue in the new box wizard by making the box name static [#2792](https://github.com/sandboxie-plus/Sandboxie/issues/2792)
- fixed issue with Firefox/Thunderbird [#2799](https://github.com/sandboxie-plus/Sandboxie/issues/2799)



## [1.8.3 / 5.63.3] - 2023-04-05

### Fixed
- fixed issue with WFP support and driver verifier



## [1.8.2a / 5.63.2] - 2023-04-02

### Changed
- disabled token-based workarounds when in compartment mode

### Fixed
- fixed issue with the new SBIE2307 message being triggered on media removal
- excluded some old token hacks (for Firefox) from being disabled
- fixed long-standing ping issue with compartment type boxes [#1608](https://github.com/sandboxie-plus/Sandboxie/issues/1608)



## [1.8.2 / 5.63.2] - 2023-04-01

### Added
- reworked CreateAppContainerToken hook to return a restricted token for the issue [#2762](https://github.com/sandboxie-plus/Sandboxie/issues/2762)
  - Note: this behaviour can be disabled with 'FakeAppContainerToken=program.exe,n'
- enabled app container compatibility in Application Compartment mode
  - Note: this should improve Microsoft Edge compatibility
- added web browser compatibility template wizard [#2761](https://github.com/sandboxie-plus/Sandboxie/issues/2761)
- added a mechanism to dynamically detect Chromium and Firefox based browsers
  - Note: the new mechanism can be disabled using 'DynamicImageDetection=program.exe,n'

### Changed
- renamed 'DropAppContainerTokens=program.exe,n' to 'DropAppContainerToken=program.exe,n'
- 'DropAppContainerToken=program.exe,y' can now be used in Application Compartment boxes, however it is not recommended security-wise
- the desktop security workaround used for Chrome, Firefox and Acrobat is now enabled by default, you can disable it with "UseSbieDeskHack=n"
  - Note: this should allow Electron apps to run without 'SpecialImage=chrome,program.exe'
- disabled old token hacks, as these seem to be no longer required with the new App Container token
  - Note: in case of issues with Microsoft Edge, Chrome, Firefox or Acrobat, they can be re-enabled using 'DeprecatedTokenHacks=y'
- updated to Inno Setup 6.2.2 which also comes with a new installer icon

### Fixed
- fixed issue with Global Settings INI section editing
- fixed issue with 'UseRegDeleteV2=y' [#2756](https://github.com/sandboxie-plus/Sandboxie/issues/2756)
- autorun path now supports any length [#2769](https://github.com/sandboxie-plus/Sandboxie/pull/2769) (thanks Sapour)
- recovery window: delete confirmation dialog is no longer shown when no file/folder is selected [#2771](https://github.com/sandboxie-plus/Sandboxie/pull/2771) (thanks Sapour)
- fixed WeChat crash issue [#2772](https://github.com/sandboxie-plus/Sandboxie/pull/2772)

### Removed
- removed obsolete workaround for Maxthon 4



## [1.8.1 / 5.63.1] - 2023-03-12

### Added
- added certificate protection [#2722](https://github.com/sandboxie-plus/Sandboxie/issues/2722)

### Fixed
- fixed issue with finder search in trace log
- fixed issue with NT namespace virtualization [#2701](https://github.com/sandboxie-plus/Sandboxie/issues/2701)
- fixed issue with "Run Unsandboxed" [#2710](https://github.com/sandboxie-plus/Sandboxie/issues/2710)
- fixed issue with new box wizard [#2729](https://github.com/sandboxie-plus/Sandboxie/issues/2729)
- fixed issue with breakout processes and user-restricted sandboxes [#2732](https://github.com/sandboxie-plus/Sandboxie/issues/2732)
- fixed a couple of UI issues [#2733](https://github.com/sandboxie-plus/Sandboxie/issues/2733)
- fixed useless help button [#2748](https://github.com/sandboxie-plus/Sandboxie/issues/2748)



## [1.8.0 / 5.63.0] - 2023-02-27

### Added
- Run Menu now supports folders, to be used by entering foldername1\foldername2\entryname in the Name column of the UI
- added a tray indicator for pending updates
- added virtualization for CreateDirectoryObject(Ex) and OpenDirectoryObject (improves security, prevents name squatting)
  - Note: this can be disabled using 'NtNamespaceIsolation=n'

### Changed
- 'OpenProtectedStorage=y' has been replaced with a template
- moved all built-in access rules to a set of default templates
- moved WinInetCache control to a template OpenWinInetCache; 'CloseWinInetCache=y' is now obsolete
- added hook for CreateAppContainerToken, which should also improve compatibility with other apps [#1926](https://github.com/sandboxie-plus/Sandboxie/issues/1926)
  - Note: Template_Edge_Fix is no longer required
- replaced a few icons
- moved the "Support" global settings page above the "Advanced Config" page and renamed it to "Support & Updates"
- when dragging and dropping a file on the SandMan UI to run it, the currently selected box will be preselected in the box picker dialog
- improved access rule handling [#2633](https://github.com/sandboxie-plus/Sandboxie/discussions/2633)
- SbieCtrl now uses the new update format when checking for updates
- added prioritization of primary matches over auxiliary matches to rule specificity

### Fixed
- added AppContainer support for Compartment type boxes
- FIXED SECURITY ISSUE ID-22: NtCreateSectionEx was not filtered by the driver
- fixed issue starting services without a system token
- fixed issues with new file migration settings [#2700](https://github.com/sandboxie-plus/Sandboxie/issues/2700)
- fixed shell integration on ARM64 [#2685](https://github.com/sandboxie-plus/Sandboxie/issues/2685)
- fixed new issues with driver verifier [#2708](https://github.com/sandboxie-plus/Sandboxie/issues/2708)



## [1.7.2 / 5.62.2] - 2023-02-05

### Changed
- reorganized box options once more, the old box layout is default again
- SBIE2227 indicating volume without 8.3 name support is now disabled by default
  - Note: you can use "EnableVerboseChecks=y" to re-enable this check

### Fixed
- fixed delete v1/v2 display now respecting global presets
- avoid blocking Windows Explorer when dragging [#2660](https://github.com/sandboxie-plus/Sandboxie/pull/2660)
- fixed issue with QtSingleApp [#2659](https://github.com/sandboxie-plus/Sandboxie/issues/2659)
- fixed updater sometimes failing to create a temporary directory [#2615](https://github.com/sandboxie-plus/Sandboxie/issues/2615)
- fixed issue with snapshot removal [#2663](https://github.com/sandboxie-plus/Sandboxie/issues/2663)
- fixed issue with symbolic links [#2606](https://github.com/sandboxie-plus/Sandboxie/issues/2606)
- fixed issues with AppContainer isolation, app container tokens are now dropped by default
  - Note: this behaviour can be disabled with 'DropAppContainerTokens=program.exe,n'



## [1.7.1 / 5.62.1] - 2023-01-30

### Added
- added option to create a new sandbox to run from the box picker dialog
- added sandbox creation wizard (not available in Vintage View mode)
- added ability to open all COM classes [#2448](https://github.com/sandboxie-plus/Sandboxie/issues/2448)
  - Note: use OpenClsid={00000000-0000-0000-0000-000000000000} to open all
- the SandMan UI now indicates if a sandboxed process has an elevated (admin) or system token
- DropAdminRights can now be configured per process [#2293](https://github.com/sandboxie-plus/Sandboxie/issues/2293)
- added self-removing boxes [#1936](https://github.com/sandboxie-plus/Sandboxie/issues/1936)
- added Ctrl+F search filter to the box picker dialog
- added menu options to edit the Templates.ini and the Sandboxie-Plus.ini

### Changed
- refactored network blocking code in driver
- box options now show the expanded paths where appropriate
- made new box option layout the default (can be changed in appearance settings)

### Fixed
- fixed BlockNetworkFiles=y not working together with RestrictDevices=y [#2629](https://github.com/sandboxie-plus/Sandboxie/issues/2629)
- fixed SandMan crash issue introduced in 1.7.0
- fixed trace log filter being case-sensitive
- fixed performance issues with Delete V2
- fixed issue with NtQueryDirectoryFile data alignment [#2443](https://github.com/sandboxie-plus/Sandboxie/issues/2443)
- fixed issue with Microsoft Edge 111 dev build [#2631](https://github.com/sandboxie-plus/Sandboxie/issues/2631)
- fixed issue with mio sockets [#2617](https://github.com/sandboxie-plus/Sandboxie/issues/2617)
- fixed issue with Run Menu entries created from the options/settings window [#2610](https://github.com/sandboxie-plus/Sandboxie/issues/2610)
- fixed issues with the start menu when using snapshots [#2589](https://github.com/sandboxie-plus/Sandboxie/issues/2589)



## [1.7.0 / 5.62.0] - 2023-01-27

### Added
- added OnFileRecovery trigger allowing to check files before recovering them [#2202](https://github.com/sandboxie-plus/Sandboxie/issues/2202)
- added more presets to sandbox options
  - Note: these can only be changed when the box is empty
- added new file migration option page with additional settings
- added SBIE2113/SBIE2114/SBIE2115 message to indicate when files are not migrated due to presets
- added 'NoParallelLoading=y' to disable parallel loading of dlls to debug loader issues

### Changed
- moved SeparateUserFolders checkbox from global settings to per box options

### Fixed
- resolved SbieDll.dll incompatibility with shadow stack and enabled /CETCOMPAT for SbieDll.dll [#2559](https://github.com/sandboxie-plus/Sandboxie/issues/2559)
- added missing registry hooks to improve compatibility with newer applications
- fixed permission issue with registry entries in privacy mode boxes



## [1.6.7 / 5.61.7] - 2023-01-24

### Added
- added option to Sandboxie Classic to apply a supporter certificate

### Changed
- time-limited certificates now have 1 more month of validity to improve the renewal experience

### Fixed
- fixed issue with Hebrew language (Classic UI) [#2608](https://github.com/sandboxie-plus/Sandboxie/issues/2608)
- fixed issue with start menu integration and snapshots [#2589](https://github.com/sandboxie-plus/Sandboxie/issues/2589)



## [1.6.6 / 5.61.6] - 2023-01-16

### Changed
- reworked trace log retrieval for vastly improved performance
- improved list/tree finder
- improved trace logging
- enabled drop admin rights option for compartment boxes
  - Note: programs started unsandboxed can not have rights dropped, but UAC prompts and elevation attempts from within the sandbox are blocked

### Fixed
- fixed potential BSoD issue in the driver
- fixed crash in the trace log [#2599](https://github.com/sandboxie-plus/Sandboxie/issues/2599)
- fixed tray issue [#2600](https://github.com/sandboxie-plus/Sandboxie/pull/2600) (okrc)
- fixed issues with shortcuts [#2601](https://github.com/sandboxie-plus/Sandboxie/pull/2601) (okrc)



## [1.6.5 / 5.61.5] - 2023-01-10

### Added
- added user mode system call tracing, now syscalls can be logged in compartment boxes as well as all Win32k syscalls
- added nt object view to trace log

### Changed
- reworked trace log model, now it can load more than a million entries in less than one second
- ApiLog support is now hidden from the trace UI when the appropriate DLLs are missing

### Fixed
- fixed issue with Microsoft Edge in a Security Hardened box [#2571](https://github.com/sandboxie-plus/Sandboxie/issues/2571)
- opened OpenIpcPath=\\{BEC19D6F-D7B2-41A8-860C-8787BB964F2D} on ARM64 systems
- fixed incompatibility with Windows 11 21H2 ARM64 [#2431](https://github.com/sandboxie-plus/Sandboxie/issues/2431)



## [1.6.4 / 5.61.4] - 2022-12-31

### Added
- added option to disable sandbox clean-up on startup [#2553](https://github.com/sandboxie-plus/Sandboxie/issues/2553)
- added contribution guidelines in the Help menu for both Plus and Classic UIs [#2551](https://github.com/sandboxie-plus/Sandboxie/pull/2551)

### Fixed
- fixed issue with auto-delete sandbox on SandMan startup [#2555](https://github.com/sandboxie-plus/Sandboxie/issues/2555)
- fixed issue with Windows 11 context menu when SandMan was not already running [#2284](https://github.com/sandboxie-plus/Sandboxie/issues/2284)
- fixed issue with the display about cmbDefault [#2560](https://github.com/sandboxie-plus/Sandboxie/pull/2560) (okrc)
- fixed issue with colour inaccuracy [#2570](https://github.com/sandboxie-plus/Sandboxie/pull/2570) (okrc)
- fixed issue with Templates.ini loading on first start [#2574](https://github.com/sandboxie-plus/Sandboxie/issues/2574)
- fixed Cyberpunk 2077 not being able to load mods when sandboxed
- fixed performance issue in games
- fixed FFS hooking issue observed in Windows 11 ARM64 build 22621.819



## [1.6.3 / 5.61.3] - 2022-12-21

### Changed
- improved Network Location Awareness template



## [1.6.2b / 5.61.2] - 2022-12-21

### Fixed
- fixed issue with update label when "Version Updates" drop-down menu was set to "Ignore"
- fixed issue with WoW64 thunking on 32-bit Windows 10 systems [#2546](https://github.com/sandboxie-plus/Sandboxie/issues/2546)
- fixed issue with auto delete option not working in sandboxes [#2531](https://github.com/sandboxie-plus/Sandboxie/issues/2531)
  - Note: a clean-up is now done after each reboot
- fixed issue with Network Location Awareness under Windows 11 [#2530](https://github.com/sandboxie-plus/Sandboxie/issues/2530)
- fixed issues with recovery window [#2458](https://github.com/sandboxie-plus/Sandboxie/issues/2458)



## [1.6.2a / 5.61.2] - 2022-12-19

### Fixed
- fixed crash issue in Vintage UI introduced in 1.6.1a



## [1.6.2 / 5.61.2] - 2022-12-19

### Added
- added template for Tencent TIM [#2516](https://github.com/sandboxie-plus/Sandboxie/pull/2516) (thanks TooYoungTooSimp)



## [1.6.1b / 5.61.1] - 2022-12-16

### Added
- added game/presentation mode [#2534](https://github.com/sandboxie-plus/Sandboxie/issues/2534)
- added option to pick a custom box icon

### Fixed
- fixed support setting page not showing version updates properly



## [1.6.1a / 5.61.1] - 2022-12-07

### Added
- added "Run Sandboxed" command to the sandbox menu
- DefaultBox can now be replaced with another sandbox [#2445](https://github.com/sandboxie-plus/Sandboxie/issues/2445)

### Fixed
- improved fix for [#2495](https://github.com/sandboxie-plus/Sandboxie/issues/2495)



## [1.6.1 / 5.61.1] - 2022-12-04

### Added
- added global option to introduce Run Menu entries to all boxes

### Changed
- reorganized command prompt entries [#2451](https://github.com/sandboxie-plus/Sandboxie/issues/2451)
- the "live" update channel is now part of the "preview" channel for which version updates can now be disabled

### Fixed
- fixed issue with support setting drop-down menu multiplying [#2502](https://github.com/sandboxie-plus/Sandboxie/pull/2502) (okrc)
- added translations folder as deprecated, to be removed upon installation [#2500](https://github.com/sandboxie-plus/Sandboxie/pull/2500) (lufog)
- fixed issue with disk usage of hidden items not counted [#2503](https://github.com/sandboxie-plus/Sandboxie/pull/2503) (okrc)
- fixed issue with boolean settings which can also be set per process [#2495](https://github.com/sandboxie-plus/Sandboxie/issues/2495)
- fixed issue with disk usage of hidden items not counted [#2503](https://github.com/sandboxie-plus/Sandboxie/pull/2503)



## [1.6.0 / 5.61.0] - 2022-11-26

### Added
- added ability to import/export boxes to .7z files
- added new update mechanism allowing for incremental updates
  - used for nightly test builds in the "live" update channel
  - used to update Templates.ini and translations after installation [#1105](https://github.com/sandboxie-plus/Sandboxie/issues/1105)

### Changed
- restructured the box context menu
- SandMan translations are now compressed and located in translations.7z

### Fixed
- fixed issue with recycle icon not updated in time [#2457](https://github.com/sandboxie-plus/Sandboxie/issues/2457) (thanks okrc)
- fixed issue with "index out of range" [#2470](https://github.com/sandboxie-plus/Sandboxie/pull/2470) (thanks okrc)
- fixed issue starting SandMan after install [#2284](https://github.com/sandboxie-plus/Sandboxie/issues/2284)
- fixed encoding issue with my_version.h [#2475](https://github.com/sandboxie-plus/Sandboxie/issues/2475)
- fixed issue with empty group blinking sequence [#2486](https://github.com/sandboxie-plus/Sandboxie/pull/2486) (thanks okrc)



## [1.5.3 / 5.60.3] - 2022-11-08

### Added
- boxes set to auto-delete are now marked with a small red recycle symbol
- added Vietnamese language on Plus UI [#2438](https://github.com/sandboxie-plus/Sandboxie/pull/2438)

### Fixed
- fixed issue with box options [#2400](https://github.com/sandboxie-plus/Sandboxie/issues/2400)
- fixed issue with Smart App Control [#2341](https://github.com/sandboxie-plus/Sandboxie/issues/2341)
- fixed issue with snapshots when using privacy boxes [#2427](https://github.com/sandboxie-plus/Sandboxie/issues/2427)
- fixed issue with m_pColorslider change not applied [#2433](https://github.com/sandboxie-plus/Sandboxie/pull/2433) (thanks okrc)
- fixed issue with switching snapshots when the file panel is open
- fixed issue with file panel when an empty box is selected [#2419](https://github.com/sandboxie-plus/Sandboxie/issues/2419)
- fixed issue with menu icon not being disabled [#2406](https://github.com/sandboxie-plus/Sandboxie/issues/2406)
- fixed compatibility issue with Microsoft Edge [#2312](https://github.com/sandboxie-plus/Sandboxie/issues/2312)
- fixed UsePrivacyMode=y compatibility with Windows 7 [#2423](https://github.com/sandboxie-plus/Sandboxie/issues/2423)
- fixed minor issue during Sandboxie Plus uninstall [#2421](https://github.com/sandboxie-plus/Sandboxie/issues/2421)
- fixed BSoD issue when driver initialisation fails (introduced in 1.5.1) [#2431](https://github.com/sandboxie-plus/Sandboxie/issues/2431)
- fixed fake paths being listed even if true paths do not exist [#2403](https://github.com/sandboxie-plus/Sandboxie/issues/2403)
- fixed issue with Firefox 106.x requesting write access to plugin executables [#2391](https://github.com/sandboxie-plus/Sandboxie/issues/2391) [#2411](https://github.com/sandboxie-plus/Sandboxie/issues/2411)



## [1.5.2 / 5.60.2] - 2022-10-28

### Changed
- utility groups are now cleaned up automatically
- improved removal of leftovers [#2409](https://github.com/sandboxie-plus/Sandboxie/pull/2409)

### Fixed
- fixed issues with SBIE2227 on virtual drives
- fixed issues on native 32-bit Windows introduced with 1.5.0 [#2401](https://github.com/sandboxie-plus/Sandboxie/issues/2401)



## [1.5.1 / 5.60.1] - 2022-10-26

### Added
- added SBIE2227 warning when a sandbox is located on a volume without 8.3 name support
- added template for Tencent QQ [#2367](https://github.com/sandboxie-plus/Sandboxie/issues/2367)

### Fixed
- fixed issues when renaming a sandbox with a custom path [#2368](https://github.com/sandboxie-plus/Sandboxie/issues/2368)
- properly fixed the Firefox 106 issue [46e9979](https://github.com/sandboxie-plus/Sandboxie/commit/46e99799e2b753b85224dc921ec141a05025acfd)
- fixed issue with alternative UI modes [#2380](https://github.com/sandboxie-plus/Sandboxie/issues/2380)
- fixed command line corruption with breakout processes [#2377](https://github.com/sandboxie-plus/Sandboxie/issues/2377)
- fixed issues with Privacy Enhanced box types [#2342](https://github.com/sandboxie-plus/Sandboxie/issues/2342)
- fixed issue with boxed object directory initialisation [#2342](https://github.com/sandboxie-plus/Sandboxie/issues/2342)
- Sandboxie no longer leaves behind permanent directory objects
- FIXED SECURITY ISSUE ID-21: AlpcConnectPortEx was not filtered by the driver [#2396](https://github.com/sandboxie-plus/Sandboxie/issues/2396)
- fixed issues with program control options [#2395](https://github.com/sandboxie-plus/Sandboxie/issues/2395)



## [1.5.0 / 5.60.0] - 2022-10-19

### Added
- added support for Windows on ARM64 [#1321](https://github.com/sandboxie-plus/Sandboxie/issues/1321) [#645](https://github.com/sandboxie-plus/Sandboxie/issues/645)
  - ported SbieDrv for ARM64
  - ported low-level injection mechanism for ARM64/ARM64EC
  - ported syscall hooks for ARM64/ARM64EC
  - ported SbieDll.dll to ARM64/ARM64EC
  - Note: ARM32 on ARM64 is not implemented and will terminate with message SBIE2338
  - Note: when Sandboxie is running, it disables the use of CHPE binaries for x86 processes globally - as required for the forced process functionality. This can be disabled by adding the global option "DisableCHPE=n" to the Sandboxie.ini, which will terminate x86 processes started outside the sandbox with message SBIE2338, instead of being forced

### Changed
- reworked API compatibility check
- breakout process is now available for all users

### Fixed
- fixed issue with Win32 hooks in x86 applications
- avoid window overlap when editing templates [#2339](https://github.com/sandboxie-plus/Sandboxie/pull/2339) (thanks okrc)
- fixed incorrect write of OpenWinClass UI setting [#2347](https://github.com/sandboxie-plus/Sandboxie/pull/2347) (thanks okrc)
- fixed issue with local template [#2338](https://github.com/sandboxie-plus/Sandboxie/pull/2338) (thanks okrc)
- fixed Edge WebView2 compatibility issue [#2350](https://github.com/sandboxie-plus/Sandboxie/issues/2350)
- added provisional workaround for Firefox 106 content process sandbox issue
- fixed bug with renaming sandboxes [#2358](https://github.com/sandboxie-plus/Sandboxie/pull/2358) (thanks okrc)



## [1.4.2 / 5.59.2] - 2022-10-10

### Added
- added tooltips to resource access modes [#2300](https://github.com/sandboxie-plus/Sandboxie/issues/2300)
- added UI option to control ApplyElevateCreateProcessFix [#2302](https://github.com/sandboxie-plus/Sandboxie/issues/2302)
- added message 2226 if a process needs 'ApplyElevateCreateProcessFix=y'

### Changed
- moved Restrictions tab from the new Security page back to the General page

### Fixed
- fixed wrong button captions in the breakout process page
- fixed issue with saving box recovery options
- fixed the display problem of SandMan [#2306](https://github.com/sandboxie-plus/Sandboxie/pull/2306) (thanks okrc)
- fixed theme not auto-changing [#2307](https://github.com/sandboxie-plus/Sandboxie/pull/2307)
- fixed issue with saving SandMan window state on Windows shutdown
- fixed miscellaneous minor issues [#2301](https://github.com/sandboxie-plus/Sandboxie/issues/2301)
- fixed issue with Microsoft Edge introduced in 106.x [#2325](https://github.com/sandboxie-plus/Sandboxie/issues/2325)
- fixed Vivaldi hooking issue, UseVivaldiWorkaround is no longer needed [#1783](https://github.com/sandboxie-plus/Sandboxie/issues/1783)
- fixed issues with miscellaneous tab on the advanced options page [#2315](https://github.com/sandboxie-plus/Sandboxie/issues/2315#issuecomment-1272544086)



## [1.4.1 / 5.59.1] - 2022-10-05

### Added
- added dark title bar support for Windows 11 [#2299](https://github.com/sandboxie-plus/Sandboxie/pull/2299)

### Changed
- in Sbie 5.28 and later WinInetCache is open, which breaks IE's source view, therefore it can now be disabled with 'CloseWinInetCache=y'

### Fixed
- fixed WarnProcess and WarnFolder not working with certain configurations



## [1.4.0 / 5.59.0] - 2022-09-30

### Added
- added integrated run from start menu [#1836](https://github.com/sandboxie-plus/Sandboxie/issues/1836)
- added start menu enumeration [#1570](https://github.com/sandboxie-plus/Sandboxie/issues/1570)
- added UI for breakout processes [#1904](https://github.com/sandboxie-plus/Sandboxie/issues/1904)
- added option to customise double-click action per sandbox
- added new miscellaneous tab in the advanced options tab allowing to configure specific processes and other advanced options
- added "SeparateUserFolders=y" and "SandboxieLogon=y" to the sandbox options dialog
- added icons to the section labels on the option pages

### Changed
- prepared for Qt 6.3.1
- restructured the general settings page
- restructured the sandbox options page, added a new tab and moved some of the advanced options there

### Fixed
- fixed menu bar issue in Plus UI [#2280](https://github.com/sandboxie-plus/Sandboxie/pull/2280) (thanks okrc)



## [1.3.5 / 5.58.5] - 2022-09-26

### Added
- added localisation to Windows 11 shell menu [#2229](https://github.com/sandboxie-plus/Sandboxie/issues/2229)

### Changed
- improved recovery window behaviour in Plus UI [#2266](https://github.com/sandboxie-plus/Sandboxie/issues/2266)

### Fixed
- fixed issues with stale data in Sandboxie-Plus.ini [#2248](https://github.com/sandboxie-plus/Sandboxie/pull/2248) (thanks okrc)
- fixed issue with dummy manifests [#2252](https://github.com/sandboxie-plus/Sandboxie/issues/2252)
- fixed issue with XYplorer [#2230](https://github.com/sandboxie-plus/Sandboxie/issues/2230)
- fixed crash in Plus UI [e9e21c2](https://github.com/sandboxie-plus/Sandboxie/commit/e9e21c215ed87cf1d5aa999407ab2f99d5da9e4a)
- fixed m_pCleanUpButton is displayed empty when NoIcons=1 [#2273](https://github.com/sandboxie-plus/Sandboxie/pull/2273) (thanks okrc)



## [1.3.4 / 5.58.4] - 2022-09-19

### Added
- added NoRenameWinClass to the Plus UI
- added Windows.UI.* to the list of hardcoded well-known classes to resolve issues with WinUI apps [#2109](https://github.com/sandboxie-plus/Sandboxie/issues/2109)

### Changed
- NoRenameWinClass now supports wildcards

### Fixed
- fixed issue with default box not being detected on start [#2195](https://github.com/sandboxie-plus/Sandboxie/issues/2195)
- fixed move sandbox menu issue [#2225](https://github.com/sandboxie-plus/Sandboxie/issues/2225) (thanks okrc)
- fixed issues with stale data in Sandboxie-Plus.ini [#2234](https://github.com/sandboxie-plus/Sandboxie/pull/2234) (thanks okrc)
- fixed autostart issue [#2219](https://github.com/sandboxie-plus/Sandboxie/issues/2219)
- fixed firewall UI issue, all programs entries were missing *, prefix [#2247](https://github.com/sandboxie-plus/Sandboxie/issues/2247)
- fixed BlockPorts template with a missing *, prefix [4420ba4](https://github.com/sandboxie-plus/Sandboxie/commit/4420ba4448a797b7369917058c34e8a78c2ec9fc)
- fixed issues with various Electron apps [#2217](https://github.com/sandboxie-plus/Sandboxie/issues/2217) [#2235](https://github.com/sandboxie-plus/Sandboxie/issues/2235) [#2201](https://github.com/sandboxie-plus/Sandboxie/issues/2201) [#2166](https://github.com/sandboxie-plus/Sandboxie/issues/2166)
  - now the default behaviour is UseElectronWorkaround=n

### Removed
- removed obsolete VPNTunnel template



## [1.3.3 / 5.58.3] - 2022-09-12

### Added
- added domain\user notation when the LogFile registry setting is applied as workaround for [#2207](https://github.com/sandboxie-plus/Sandboxie/issues/2207)
  - Usage: in "HKLM\SYSTEM\CurrentControlSet\Services\SbieSvc" add REG_SZ "LogFile" with "3;[path]\Sandboxie.log"
- added option to block host processes from accessing sandboxed ones [#2132](https://github.com/sandboxie-plus/Sandboxie/issues/2132)
  - Usage: DenyHostAccess=Program.exe,y
  - Note: by default, this protection only applies for write access, that is, unsandboxed processes will still be able to obtain read-only access
  - to prevent host processes from obtaining read access, ConfidentialBox=y must also be set, which requires a supporter certificate
- added compatibility template for ReHIPS
- added creation of all default folders in privacy box type [#2218](https://github.com/sandboxie-plus/Sandboxie/issues/2218)

### Changed
- improved SandMan settings behaviour for non-admin users [#2123](https://github.com/sandboxie-plus/Sandboxie/issues/2123)

### Fixed
- fixed issues with group moving via drag and drop
- approved more required syscalls [#2190](https://github.com/sandboxie-plus/Sandboxie/issues/2190)
- fixed issues when deleting box content and the file panel view is open
- fixed issue with config protection [#2206](https://github.com/sandboxie-plus/Sandboxie/issues/2206)
- fixed issue with default box [#2195](https://github.com/sandboxie-plus/Sandboxie/issues/2195)
- fixed issue with keyboard delete shortcut for process termination

### Removed
- removed obsolete Online Armor template



## [1.3.2 / 5.58.2] - 2022-08-30

### Added
- added icons to sub tabs in the box options dialog
- recovery and message pop-up menu options are not persisting across UI restarts any more
- added new box colour, a white box indicates that it's not really a sandbox and is displayed when the user specified OpenFilePath=* or alike

### Changed
- Sandboxie no longer issues message 1301 when forced processes are temporarily disabled
  - the message can be re-enabled with "NotifyForceProcessDisabled=y"
- reworked the "Open COM" checkbox mechanism in the plus UI
  - now it uses a template and it can also keep COM closed while OpenIpcPath=* is set

### Fixed
- fixed compatibility issue with Proxifier [#2163](https://github.com/sandboxie-plus/Sandboxie/issues/2163)
- fixed encoding issue with Korean translation [#2173](https://github.com/sandboxie-plus/Sandboxie/pull/2173)
- fixed issues with update available message



## [1.3.1 / 5.58.1] - 2022-08-20

### Added
- added ability to switch the fusion theme independently from the dark theme
- added ability to download updates from the support page
- added missing system calls to the hardened box type [88bc06a](https://github.com/sandboxie-plus/Sandboxie/commit/88bc06a0c7368a81c80a77d7a89ddc73455abb25) [b775264](https://github.com/sandboxie-plus/Sandboxie/commit/b775264a4824e49b554f1b776c377170e5f90797) [04b2377](https://github.com/sandboxie-plus/Sandboxie/commit/04b23770f53597c12eda9122c774ed5165129147) (thanks Mr.X)
- added search box to the Plus UI Settings and box options dialog [#2134](https://github.com/sandboxie-plus/Sandboxie/issues/2134)
- added Korean translation to the Plus UI [#2133](https://github.com/sandboxie-plus/Sandboxie/pull/2133) (thanks VenusGirl)
- added grouping to SandMan tray menu [#2148](https://github.com/sandboxie-plus/Sandboxie/issues/2148)

### Changed
- improved info label
- the vintage mode look is even more vintage now
- reloading the configuration with the SandMan command "Options -> Reload INI file" now updates the list of approved syscalls
- made rule specificity more specific, now a rule with less wildcards overrules a rule with more wildcards
  - Note: trailing wildcards are evaluated separately

### Fixed
- fixed issue with displaying sandbox configuration [#2111](https://github.com/sandboxie-plus/Sandboxie/issues/2111)
- fixed flashing issue when switching views [#2050](https://github.com/sandboxie-plus/Sandboxie/issues/2050)
- fixed inconsistencies with various checkboxes in the Plus UI [ef4ac1b](https://github.com/sandboxie-plus/Sandboxie/commit/ef4ac1b6b34d505e46515e9aabb98411a9b1751e) [06c89e3](https://github.com/sandboxie-plus/Sandboxie/commit/06c89e3f45036f593fed7a0d0d59d54313e8ca77)
- fixed a certificate validation issue [238cb44](https://github.com/sandboxie-plus/Sandboxie/commit/238cb44969923479148e210814ab91d2428ec4b0)
- fixed issue with "UseRuleSpecificity" setting [#2124](https://github.com/sandboxie-plus/Sandboxie/issues/2124) [file.c#L965-L966](https://github.com/sandboxie-plus/Sandboxie/blob/ff759692a222cf7c492cb4d5cfd76c79fbde1c2b/Sandboxie/core/drv/file.c#L965-L966)



## [1.3.0 / 5.58.0] - 2022-08-09

### Added
- added hook configuration for ntoskrnl/ntdll
  - individual ntdll hooks can be disabled using "DisableWinNtHook=..."
- added a new Security Hardened Box Mode; add "UseSecurityMode=y" to enable
  - when this setting is enabled, it combines "SysCallLockDown=y" which limits the use of NT system calls with "DropAdminRights=y" and "RestrictDevices=y"
  - only calls configured in the global section as "ApproveWinNtSysCall=..."/"ApproveWin32SysCall=..." will be executed with the original token
  - all non-approved NT syscalls will be executed with the sandboxed token, this may break compatibility in certain scenarios
  - additional syscalls may need to be allowed, this has to be done in the [GlobalSettings] and the driver must be restarted
  - Note: boxes created as Security Hardened with prior builds will be displayed as normal in the UI from now on
  - the Security Hardened icons are now repurposed for the new Super Extra Security Hardened Box Mode
  - Note: the new enhanced security features require a supporter certificate
- added browse option to the "force process" tab
- added support reminder dialog

### Changed
- replaced the "DeviceSecurity" template with a dedicated setting "RestrictDevices=y"
  - Note: when needed, more "NormalFilePath=..." entries can be added to open specific devices
- rule specificity is now even more specific, an exact rule now overrules those ending with a wildcard



## [1.2.8b / 5.57.7] - 2022-08-08

### Fixed
- fixed issue with context menu setup on Windows 11
- fixed column issue in vintage mode [#2103](https://github.com/sandboxie-plus/Sandboxie/issues/2103)



## [1.2.8 / 5.57.7] - 2022-08-05

### Fixed
- fixed missing uninstall routine in SandMan



## [1.2.7 / 5.57.7] - 2022-07-31

### Added
- added option for alternating row colours in all lists [#2073](https://github.com/sandboxie-plus/Sandboxie/issues/2073)

### Changed
- SandboxieLogon is now disabled by default as it wasn't compatible with third-party malware tools [#2025](https://github.com/sandboxie-plus/Sandboxie/issues/2025)
- the access view list now adds the trailing "*" to file and key paths the same way the driver does [2039](https://github.com/sandboxie-plus/Sandboxie/issues/2039)
- setup of shell integration is now done by SandMan, not the installer
- uninstaller can now remove the sandbox folders [#1235](https://github.com/sandboxie-plus/Sandboxie/pull/1235)



## [1.2.6 / 5.57.6] - 2022-07-25

### Changed
- reworked saving of global options

### Fixed
- fixed issue with the Delete Content option [#2043](https://github.com/sandboxie-plus/Sandboxie/issues/2043)
- fixed issue with box preferences [#2046](https://github.com/sandboxie-plus/Sandboxie/issues/2046)
- fixed issue with the Delete V2 registry



## [1.2.5 / 5.57.5] - 2022-07-22

### Changed
- improved a few icons

### Fixed
- fixed a certificate validation issue



## [1.2.4 / 5.57.4] - 2022-07-21

### Added
- added a delete button to the recovery window [#2024](https://github.com/sandboxie-plus/Sandboxie/issues/2024)

### Changed
- improved the tree selection display

### Fixed
- fixed issues with the file panel
- fixed issue with some key bindings [#2030](https://github.com/sandboxie-plus/Sandboxie/issues/2030)
- fixed issue with RemoveSidName when terminating SbieSvc
- fixed issue with the new hooking mechanism
- fixed BSoD issue with Win32k hooks introduced in 1.2.0 [#2035](https://github.com/sandboxie-plus/Sandboxie/issues/2035)
- fixed issue with Element 1.11 and Electron workaround [#2023](https://github.com/sandboxie-plus/Sandboxie/issues/2023)



## [1.2.3 / 5.57.3] - 2022-07-13

### Fixed
- fixed issues with the new menu code

### Changed
- reworked frame drawing



## [1.2.2 / 5.57.2] - 2022-07-13

### Fixed
- fixed issues with frame drawing
- fixed issues with the tray and box menu introduced in the last build
- removed focus rectangle from the tree list

### Changed
- refactored menu creation code



## [1.2.1 / 5.57.1] - 2022-07-11

### Added
- added Swedish translation to the Plus UI (thanks pb1)
- added Vintage View mode to make SandMan UI look like SbieCtrl
- added alternative tray menu mechanics
- added ability to auto-generate sandbox icons based on the border colour

### Changed
- changed box group icon to a dedicated one
- "browse content" is now available as a side panel in the main window
- animated hourglass icon overlay

### Fixed
- fixed DPI issue on Windows 7
- fixed issue with Software Compatibility tab
- fixed issue with OpenKeyPath introduced in build 1.1.1 [#2006](https://github.com/sandboxie-plus/Sandboxie/issues/2006)



## [1.2.0 / 5.57.0] - 2022-06-28

### Added
- re-engineered "SandboxieLogon=y"; it's on by default, as each sandbox gets its own SID now
  - Note: this enforces strict isolation of sandboxes from each other

### Changed
- reworked hook management, unloaded DLLs are properly unhooked now [#1243](https://github.com/sandboxie-plus/Sandboxie/issues/1243)
- the box order is now stored in Sandboxie-Plus.ini
- improved DPI scaling behaviour



## [1.1.3 / 5.56.3] - 2022-06-20

### Added
- added group-first sorting [#1922](https://github.com/sandboxie-plus/Sandboxie/issues/1922)

### Changed
- updated Classic UI Swedish translation (thanks pb1)
- restored Plus UI Turkish translation [#1419](https://github.com/sandboxie-plus/Sandboxie/issues/1419) (thanks fmbxnary)

### Fixed
- fixed issue with recovery window on delete [#1948](https://github.com/sandboxie-plus/Sandboxie/issues/1948)
- fixed double-click issue on path column [#1951](https://github.com/sandboxie-plus/Sandboxie/issues/1951)
- "AllowBoxedJobs=n" is back to the default behaviour as issues were reported [#1954](https://github.com/sandboxie-plus/Sandboxie/issues/1954)
- fixed issue with internet block [#1955](https://github.com/sandboxie-plus/Sandboxie/issues/1955)
- fixed grouping issue in the Plus UI [#1950](https://github.com/sandboxie-plus/Sandboxie/issues/1950)
- fixed issue with CredentialUIBroker.exe on Windows 11 with Win32k hooks [#1839](https://github.com/sandboxie-plus/Sandboxie/issues/1839)
- fixed issue with Delete V2 [#1939](https://github.com/sandboxie-plus/Sandboxie/issues/1939)



## [1.1.2 / 5.56.2] - 2022-06-14

### Added
- added missing file recovery log to SandMan [#425](https://github.com/sandboxie-plus/Sandboxie/issues/425)
- the immediate recovery window will now auto-close when all files have been recovered [#1498](https://github.com/sandboxie-plus/Sandboxie/issues/1498)
- the immediate recovery window of SandMan is always on top by default like in SbieCtrl; this can be disabled with "Options/RecoveryOnTop=n" [#1465](https://github.com/sandboxie-plus/Sandboxie/issues/1465)
- added option to toggle immediate recovery from the presets submenu [#1653](https://github.com/sandboxie-plus/Sandboxie/issues/1653)
- added option to disable file recovery and message pop-up globally
- added per box refresh option [#1945](https://github.com/sandboxie-plus/Sandboxie/issues/1945)

### Changed
- the desktop security workaround used for Chrome, Firefox and Acrobat can now be enabled for all processes using "UseSbieDeskHack=y"
- improved double-click behaviour [#1935](https://github.com/sandboxie-plus/Sandboxie/issues/1935)
- box size info is refreshed on file recovery

### Fixed
- fixed issue with unnecessary Sandboxie config reloads introduced in 1.1.1 [#1938](https://github.com/sandboxie-plus/Sandboxie/issues/1938)
- fixed issue with recovery window focus [#1374](https://github.com/sandboxie-plus/Sandboxie/issues/1374)
- fixed issues with desktop objects introduced in 1.1.1 [#1934](https://github.com/sandboxie-plus/Sandboxie/issues/1934)
- fixed issues with Edge startup boost using a GPO preset [#1913](https://github.com/sandboxie-plus/Sandboxie/issues/1913)



## [1.1.1 / 5.56.1] - 2022-06-07

### Added
- compatibility templates can now be viewed from the settings window [#1891](https://github.com/sandboxie-plus/Sandboxie/issues/1891)
- the refresh command is now bound to F5 [#1885](https://github.com/sandboxie-plus/Sandboxie/issues/1885)
- added more first start wizard options
- added option to permanently disable immediate recovery for any given box when it opens [#1478](https://github.com/sandboxie-plus/Sandboxie/issues/1478)
- double-click on the path column now opens the box root in Windows Explorer [#1924](https://github.com/sandboxie-plus/Sandboxie/issues/1924)

### Changed
- changed Move Box behaviour [#1879](https://github.com/sandboxie-plus/Sandboxie/issues/1879)
- improved implementation of the PreferExternalManifest option
- Win32k hooks are now by default only used for Edge and Chromium apps as they cause issues with other software [#1902](https://github.com/sandboxie-plus/Sandboxie/issues/1902) [#1912](https://github.com/sandboxie-plus/Sandboxie/issues/1912) [#1897](https://github.com/sandboxie-plus/Sandboxie/issues/1897)
- "AllowBoxedJobs=y" is now the default behaviour

### Fixed
- fixed Edge issue with Windows 11 after KB5014019
- fixed issues with the new Delete V2 mechanism when using "SeparateUserFolders=y" [#1885](https://github.com/sandboxie-plus/Sandboxie/issues/1885)
- fixed credential issue [#1770](https://github.com/sandboxie-plus/Sandboxie/pull/1770)
- fixed force process priorities [#1883](https://github.com/sandboxie-plus/Sandboxie/issues/1883)
- fixed issues with the new Delete V2 mechanism
- fixed issue with the Windows 11 menu on older Windows builds [1877](https://github.com/sandboxie-plus/Sandboxie/issues/1877)
- refresh now works without WatchBoxSize option [#1885](https://github.com/sandboxie-plus/Sandboxie/issues/1885)
- fixed crash issue with WatchBoxSize=true [#1885](https://github.com/sandboxie-plus/Sandboxie/issues/1885)
- fixed issue with recovery folder paths [#1840](https://github.com/sandboxie-plus/Sandboxie/issues/1840)
- fixed issues with Sbie desktop and wndStation affecting Acrobat Reader [#1863](https://github.com/sandboxie-plus/Sandboxie/issues/1863)
- fixed issues with box grouping [#1921](https://github.com/sandboxie-plus/Sandboxie/issues/1921) [#1920](https://github.com/sandboxie-plus/Sandboxie/issues/1920)
- fixed issues when changing language [#1914](https://github.com/sandboxie-plus/Sandboxie/issues/1914)
- fixed issue with BreakoutFolder [#1908](https://github.com/sandboxie-plus/Sandboxie/issues/1908)
- fixed issue with SbieDll.dll for x86 exception handling
- fixed issues with application-specific hives (RegLoadAppKey) affecting Visual Studio [#1576](https://github.com/sandboxie-plus/Sandboxie/issues/1576) [#1452](https://github.com/sandboxie-plus/Sandboxie/issues/1452)



## [1.1.0 / 5.56.0] - 2022-05-24

### Added
- added support for NtRenameKey (this requires UseRegDeleteV2=y) [#205](https://github.com/sandboxie-plus/Sandboxie/issues/205)
- added box size info [#1780](https://github.com/sandboxie-plus/Sandboxie/issues/1780)

### Changed
- reworked the mechanism Sandboxie uses to mark host files as deleted
  - under the new behaviour a data file (FilePaths.dat) is created in the box root instead of dummy files
  - it can be enabled with "UseFileDeleteV2=y" and also for the registry with "UseRegDeleteV2=y" which creates a reg file (RegPaths.dat)
- reworked the TlsNameBuffer mechanism to be more versatile and less error-prone
- significantly reduced the CPU usage of SandMan.exe

### Fixed
- fixed folder rename issues (this requires UseFileDeleteV2=y) [#71](https://github.com/sandboxie-plus/Sandboxie/issues/71)
- fixed issue with process access [#1603](https://github.com/sandboxie-plus/Sandboxie/issues/1603)
- fixed translation issue [#1864](https://github.com/sandboxie-plus/Sandboxie/issues/1864)
- fixed UI issue with the box selection window [#1867](https://github.com/sandboxie-plus/Sandboxie/issues/1867)
- fixed UI issue when switching languages [#1871](https://github.com/sandboxie-plus/Sandboxie/issues/1871)



## [1.0.22 / 5.55.22] - 2022-05-15

### Added
- added auto-update download and silent install option to SandMan.exe [#917](https://github.com/sandboxie-plus/Sandboxie/issues/917)
- trace monitor mode can save to file now [#1851](https://github.com/sandboxie-plus/Sandboxie/issues/1851)
- trace log now shows IPC object type information
- added support for Windows 11 context menus

### Fixed
- fixed SandMan crash issue [#1846](https://github.com/sandboxie-plus/Sandboxie/issues/1846)
- fixed issue with Windows Server 2022 build 20348
- fixed translation switching issues [#1852](https://github.com/sandboxie-plus/Sandboxie/issues/1852)



## [1.0.21 / 5.55.21] - 2022-05-10

### Added
- added "FuncSkipHook=FunctionName" option to selectively disable certain function hooks

### Changed
- improved the support certificate entry box
- changing the language no longer requires a restart on Plus UI
- fixed issue with high CPU load when using SbieCtrl to change settings

### Fixed
- fixed issue with Firefox/Chromium browsers that have been compiled with the MinGW toolchain [#538](https://github.com/sandboxie-plus/Sandboxie/issues/538)
- fixed issues with folder recovery on Plus UI [#1840](https://github.com/sandboxie-plus/Sandboxie/issues/1840) [#1380](https://github.com/sandboxie-plus/Sandboxie/issues/1380)



## [1.0.20 / 5.55.20] - 2022-05-02

### Fixed
- fixed issue with Firefox video playback introduced in the previous build [#1831](https://github.com/sandboxie-plus/Sandboxie/issues/1831)
- fixed driver-related BSoD [#1811](https://github.com/sandboxie-plus/Sandboxie/issues/1811)
- fixed issue with editing start restriction entries
- fixed issue with the network options tab [#1825](https://github.com/sandboxie-plus/Sandboxie/issues/1825)
- fixed portable mode issue if SandMan is run as admin [#1764](https://github.com/sandboxie-plus/Sandboxie/issues/1764)



## [1.0.19 / 5.55.19] - 2022-04-21

### Added
- added drag and drop support for groups [#1775](https://github.com/sandboxie-plus/Sandboxie/issues/1775)
- added Del key support to the box view for all entry types [#1779](https://github.com/sandboxie-plus/Sandboxie/issues/1779)
- added warning when trying to run explorer.exe in a box with COM open [#1716](https://github.com/sandboxie-plus/Sandboxie/issues/1716)

### Fixed
- fixed crash issue in the SandMan UI [#1772](https://github.com/sandboxie-plus/Sandboxie/issues/1772)
- fixed issue with some installers when EnableObjectFiltering is enabled [#1795](https://github.com/sandboxie-plus/Sandboxie/issues/1795)
- fixed allowing NtCreateSymbolicLinkObject to be safely used in the sandbox
- added workaround for a Vivaldi hooking issue [#1783](https://github.com/sandboxie-plus/Sandboxie/issues/1783)
  - Note: this fix is provisional, it can be disabled with UseVivaldiWorkaround=n
- fixed registry issue with snapshots [#1782](https://github.com/sandboxie-plus/Sandboxie/issues/1782)
- fixed issue with box grouping [#1778](https://github.com/sandboxie-plus/Sandboxie/issues/1778) [#1777](https://github.com/sandboxie-plus/Sandboxie/issues/1777) [#1776](https://github.com/sandboxie-plus/Sandboxie/issues/1776)
- fixed further issues with box grouping [#1698](https://github.com/sandboxie-plus/Sandboxie/issues/1698) [#1697](https://github.com/sandboxie-plus/Sandboxie/issues/1697)
- fixed issues with snapshot UI [#1696](https://github.com/sandboxie-plus/Sandboxie/issues/1696) [#1695](https://github.com/sandboxie-plus/Sandboxie/issues/1695)
- fixed issue with recovery dialog focus [#1374](https://github.com/sandboxie-plus/Sandboxie/issues/1374)



## [1.0.18 / 5.55.18] - 2022-04-13

### Added
- added minor browsers to the BlockSoftwareUpdaters template (by APMichael) [#1784](https://github.com/sandboxie-plus/Sandboxie/pull/1784)

### Changed
- failed memory read attempts to unboxed processes will no longer cause message 2111 by default
  - Note: the message can still be enabled in the settings with "NotifyProcessAccessDenied=y"
- reordered the BlockSoftwareUpdaters template (by APMichael) [#1785](https://github.com/sandboxie-plus/Sandboxie/pull/1785)

### Fixed
- fixed pipe impersonation in compartment mode
- fixed issue with box clean-up introduced in a recent build
- fixed missing trace log clean-up command [#1773](https://github.com/sandboxie-plus/Sandboxie/issues/1773)
- fixed inability to unpin programs that have been pinned to the Run Menu [#1694](https://github.com/sandboxie-plus/Sandboxie/issues/1694)



## [1.0.17 / 5.55.17] - 2022-04-02

### Added
- added checkbox for easy read access to memory of unsandboxed processes (old Sbie behaviour, not recommended)

### Changed
- improved OpenProcess/OpenThread logging

### Fixed
- fixed crash issue with the new monitor mode
- fixed issue with resource access entry parsing



## [1.0.16 / 5.55.16] - 2022-04-01

### Added
- FIXED SECURITY ISSUE ID-20: memory of unsandboxed processes can no longer be read, exceptions are possible
  - you can use ReadIpcPath=$:program.exe to allow read access to unsandboxed processes or processes in other boxes
- added "Monitor Mode" to the resource access trace, similar to the old monitor view of SbieCtrl.exe

### Changed
- EnableObjectFiltering is now enabled by default, thereby replacing Sbie's old process/thread handle filter
- the `$:` syntax now accepts a wildcard `$:*` no more specialised wildcards though

### Fixed
- fixed NtGetNextProcess being fully disabled instead of properly filtered
- fixed reworked image name resolution when creating new processes in a sandbox
- fixed regression with HideOtherBoxes=y [#1743](https://github.com/sandboxie-plus/Sandboxie/issues/1743) [#1666](https://github.com/sandboxie-plus/Sandboxie/issues/1666)



## [1.0.15 / 5.55.15] - 2022-03-24

### Fixed
- fixed memory corruption introduced in the last build causing Chrome to crash sometimes
- FIXED SECURITY ISSUE ID-18: NtCreateSymbolicLinkObject was not filtered (thanks Diversenok)



## [1.0.14 / 5.55.14] - 2022-03-23

### Added
- added notification to warn that the default update checker is lagging behind the newest release on GitHub, to ensure that only bug-free builds are offered as updates [#1682](https://github.com/sandboxie-plus/Sandboxie/issues/1682)
- added main browsers to BlockSoftwareUpdaters template (by Dyras) [#1630](https://github.com/sandboxie-plus/Sandboxie/pull/1630)
- added a warning when Sandboxie-Plus.ini is not writeable [#1681](https://github.com/sandboxie-plus/Sandboxie/issues/1681)
- added clean-up for critical sections (by chunyou128) [#1686](https://github.com/sandboxie-plus/Sandboxie/pull/1686)

### Changed
- improved command line handling for breakout processes [#1655](https://github.com/sandboxie-plus/Sandboxie/issues/1655)
- disabled SBIE2193 notification (by isaak654) [#1690](https://github.com/sandboxie-plus/Sandboxie/pull/1690)
- improved error message 6004 [#1719](https://github.com/sandboxie-plus/Sandboxie/issues/1719)

### Fixed
- fixed dark mode issue with the new tray list
- fixed not showing a warning when Sandboxie-Plus.ini is not writeable [#1681](https://github.com/sandboxie-plus/Sandboxie/issues/1681)
- fixed issue with software compatibility checkbox (thanks MitchCapper) [#1678](https://github.com/sandboxie-plus/Sandboxie/issues/1678)
- fixed issue with events on box closure not always being executed [#1658](https://github.com/sandboxie-plus/Sandboxie/issues/1658)
- fixed memory leaks in key_merge.c
- fixed issue enumerating registry keys in privacy mode
- fixed settings issue introduced in 1.0.13 [#1684](https://github.com/sandboxie-plus/Sandboxie/issues/1684)
- fixed crash issue when parsing firewall port options
- FIXED SECURITY ISSUE ID-19: a sandboxed process could obtain a handle on an unsandboxed thread with write privileges [#1714](https://github.com/sandboxie-plus/Sandboxie/issues/1714)



## [1.0.13 / 5.55.13] - 2022-03-08

### Fixed
- FIXED SECURITY ISSUE ID-17: Hard link creation was not properly filtered (thanks Diversenok)
- fixed issue with checking the certificate entry



## [1.0.12 / 5.55.12] - 2022-03-02

### Added
- added mini dump creation to SandMan.exe in case it crashes

### Changed
- disabled Chrome and Firefox phishing entries in new sandboxes (by isaak654) [#1616](https://github.com/sandboxie-plus/Sandboxie/pull/1616)
- updated Mozilla paths for the BlockSoftwareUpdaters template (by isaak654) [#1623](https://github.com/sandboxie-plus/Sandboxie/pull/1623)
- renamed "Pause Forced Programs Rules" command to "Pause Forcing Programs" (Plus only)
- reworked tray icon generation now using overlays, added busy overlay

### Fixed
- fixed issue with accessing network drives in privacy mode [#1617](https://github.com/sandboxie-plus/Sandboxie/issues/1617)
- fixed issue with ping in compartment mode [#1608](https://github.com/sandboxie-plus/Sandboxie/issues/1608)
- fixed SandMan UI freezing when a lot of processes are created and closed in a box [#1607](https://github.com/sandboxie-plus/Sandboxie/issues/1607)
- fixed command line edits not being recognised in the Run Menu [#1648](https://github.com/sandboxie-plus/Sandboxie/issues/1648)
- fixed blue screen issue in driver (thanks Diversenok)
- fixed incompatibility with Windows 11 Insider build 22563.1 [#1654](https://github.com/sandboxie-plus/Sandboxie/issues/1654)



## [1.0.11 / 5.55.11] - 2022-02-13

### Added
- added optional tray notification when box content gets auto-deleted
- added FreeDownloadManager template
- added warning when opening unsandboxed regedit [#1606](https://github.com/sandboxie-plus/Sandboxie/issues/1606)
- added languages files that were missing in official Qt 5.15.2 (by DevSplash) [#1605](https://github.com/sandboxie-plus/Sandboxie/pull/1605)

### Changed
- the asynchronous box operations introduced in the last build are now disabled by default
- moved sys tray options from general to shell integration tab
- removed "AlwaysUseWin32kHooks", now these Win32 hooks are always enabled
  - Note: you can use "UseWin32kHooks=program.exe,n" to disable them for selected programs
- updated Listary template to v6 (by isaak654) [#1610](https://github.com/sandboxie-plus/Sandboxie/pull/1610)

### Fixed
- fixed compatibility issue with SECUROM [#1597](https://github.com/sandboxie-plus/Sandboxie/issues/1597)
- fixed modality issue [#1615](https://github.com/sandboxie-plus/Sandboxie/issues/1615)
- fixed special form of OpenWinClass in Templates.ini [d6d9588](https://github.com/sandboxie-plus/Sandboxie/commit/d6d95889a91d31dd55dd2b2d136d8f80c9a8ea71)



## [1.0.10 / 5.55.10] - 2022-02-06

### Added
- added option to show only boxes in tray with running processes [#1186](https://github.com/sandboxie-plus/Sandboxie/issues/1186)
  - additional option shows only pinned boxes, in box options a box can be set to be always shown in tray list (Pinned)
- added Options menu command to reset the GUI [#1589](https://github.com/sandboxie-plus/Sandboxie/issues/1589)
- added "Run Un-Sandboxed" context menu option
- added new trigger "OnBoxDelete" that allows to specify a command that is run UNBOXED just before the box content gets deleted
  - Note: this can be used as a replacement to "DeleteCommand" [#591](https://github.com/sandboxie-plus/Sandboxie/issues/591)
- selected box operations (deletion) no longer show the progress dialog [#1061](https://github.com/sandboxie-plus/Sandboxie/issues/1061)
  - if a box with a running operation shows a blinking hour glass icon, the context menu can be used to cancel the operation

### Changed
- "HideHostProcess=program.exe" can now be used to hide Sandboxie services [#1336](https://github.com/sandboxie-plus/Sandboxie/issues/1336)
- updater blocking is now done using a template called BlockSoftwareUpdaters
- enhanced "StartProgram=..." makes "StartCommand=..." obsolete
  - for same functionality as "StartCommand=...", use "StartProgram=%SbieHome%\Start.exe ..."
- merged "Auto Start" General tab with the "Auto Exec" Advanced tab into a universal "Triggers" Advanced tab

### Fixed
- fixed a couple issues with the new breakout process feature and improved security (thanks Diversenok)
- fixed issues with re-opening windows already open [#1584](https://github.com/sandboxie-plus/Sandboxie/issues/1584)
- fixed issue with desktop access [#1588](https://github.com/sandboxie-plus/Sandboxie/issues/1588)
- fixed issue about command line invocation handling [#1133](https://github.com/sandboxie-plus/Sandboxie/issues/1133)
- fixed UI issue with main window state when switching always on top attribute [#1169](https://github.com/sandboxie-plus/Sandboxie/issues/1169)
- fixed issue with box context menu in tray list [1106](https://github.com/sandboxie-plus/Sandboxie/issues/1106)
- fixed issue with "AutoExec=..."
- fixed issues where cancelling box deletion operations didn't work [#1061](https://github.com/sandboxie-plus/Sandboxie/issues/1061)
- fixed issue with DPI scaling and colour picker dialog [#803](https://github.com/sandboxie-plus/Sandboxie/issues/803)

### Removed
- removed "UseRpcMgmtSetComTimeout=AppXDeploymentClient.dll,y" used for Free Download Manager as it broke other things
  - only if you use Free Download Manager together with the setting "RpcMgmtSetComTimeout=n" in a sandbox, you have to add the line manually to your Sandboxie.ini



## [1.0.9 / 5.55.9] - 2022-01-31

### Added
- SandMan now causes all boxed processes to update their path settings in real time when access options were modified
- added new maintenance menu option "Uninstall All" to quickly remove all components when running in portable mode
- added version number to the title bar of Sandboxie Classic
- added option to return not to a snapshot but to an empty box state while keeping all snapshots
- Sandboxie-Plus.ini can now be placed in C:\ProgramData\Sandboxie-Plus\ folder and takes precedence (for business use)
- added support for AF_UNIX on Windows to resolve issues with OpenJDK17 and later [#1009](https://github.com/sandboxie-plus/Sandboxie/issues/1009) [#1520](https://github.com/sandboxie-plus/Sandboxie/issues/1520) [#1521](https://github.com/sandboxie-plus/Sandboxie/issues/1521)

### Changed
- reworked breakout mechanism to be service based and not allowing the parent process to access the broken out child process
- enabled creation of directory junctions for sandboxed processes [#1375](https://github.com/sandboxie-plus/Sandboxie/issues/1375)
- restored back "AutoRecover=y" on box creation [#1554](https://github.com/sandboxie-plus/Sandboxie/discussions/1554)
- improved snapshot support [#1220](https://github.com/sandboxie-plus/Sandboxie/issues/1220)
- renamed "Disable Forced Programs" command to "Pause Forced Programs Rules" (Plus only)

### Fixed
- fixed BreakoutProcess not working with "EnableObjectFiltering=y"
- FIXED SECURITY ISSUE ID-16: when starting *COMSRV* unboxed, the returned process handle had full access
- fixed issue with progress dialog [#1562](https://github.com/sandboxie-plus/Sandboxie/issues/1562)
- fixed issue with handling directory junctions in Sandboxie [#1396](https://github.com/sandboxie-plus/Sandboxie/issues/1396)
- fixed a handle leak in File_NtCloseImpl
- fixed border issues on maximized windows introduced in the last build [#1561](https://github.com/sandboxie-plus/Sandboxie/issues/1561)
- fixed a couple of index overruns (thanks 7eRoM) [#1571](https://github.com/sandboxie-plus/Sandboxie/pull/1571)
- fixed issues with sysnative directory [#1403](https://github.com/sandboxie-plus/Sandboxie/issues/1403)
- fixed issue with starting SandMan when running sandboxed from context menu [#1579](https://github.com/sandboxie-plus/Sandboxie/issues/1579)
- fixed dark mode flash issue with main window creation [#1231](https://github.com/sandboxie-plus/Sandboxie/issues/1231#issuecomment-1024469681)
- fixed issues with snapshot error handling [#350](https://github.com/sandboxie-plus/Sandboxie/issues/350)
- fixed issues with the always on top option (Plus only)



## [1.0.8 / 5.55.8] - 2022-01-18

### Added
- added Portuguese of Portugal on Plus UI (by JNylson, isaak654, mpheath) [#1497](https://github.com/sandboxie-plus/Sandboxie/pull/1497)
- added "BreakoutProcess=program.exe", with this option selected applications can be started unboxed from within a box [#1500](https://github.com/sandboxie-plus/Sandboxie/issues/1500)
  - the program image must be located outside the sandbox for this to work
  - if another sandbox has "ForceProcess=program.exe" configured, it will capture the process
  - use case: set up a box with a Web browser forced, when another box opens a website, this will happen in the dedicated browser box
  - Note: "BreakoutFolder=some\path" is also available
- added silent uninstall switch `/remove /S` for Classic installer (by sredna) [#1532](https://github.com/sandboxie-plus/Sandboxie/pull/1532)

### Changed
- the filename "sandman_pt" was changed to "sandman_pt_BR" (Brazilian Portuguese) [#1497](https://github.com/sandboxie-plus/Sandboxie/pull/1497)
- the filename "sandman_ua" was changed to "sandman_uk" (Ukrainian) [#1527](https://github.com/sandboxie-plus/Sandboxie/issues/1527)
  - Note: translators are encouraged to follow the [Localisation notes and tips](https://github.com/sandboxie-plus/Sandboxie/discussions/1123#discussioncomment-1203489) before creating a new pull request
- updated Firefox update blocker (discovered by isaak654) [#1545](https://github.com/sandboxie-plus/Sandboxie/issues/1545#issuecomment-1013807831)

### Fixed
- fixed issue with opening all file access OpenFilePath=* [#971](https://github.com/sandboxie-plus/Sandboxie/issues/971)
- fixed issue with opening network shares [#1529](https://github.com/sandboxie-plus/Sandboxie/issues/1529)
- fixed possible upgrade issue with Classic installer (by isaak654) [130c43a](https://github.com/sandboxie-plus/Sandboxie/commit/130c43a62c9778b734fa625bf4f46b12d0701719)
- fixed minor issues with Classic installer (by sredna) [#1533](https://github.com/sandboxie-plus/Sandboxie/pull/1533)
- fixed issue with Ldr_FixImagePath_2 [#1507](https://github.com/sandboxie-plus/Sandboxie/issues/1507)
- when using "Run Sandboxed" with SandMan UI and the UI is off, it will stay off
- fixed issue with Util_GetProcessPidByName that should resolve the driver sometimes failing to start at boot [#1451](https://github.com/sandboxie-plus/Sandboxie/issues/1451)
- SandMan will now run in background like SbieCtrl when starting a boxed process [post506](https://forum.xanasoft.com/threads/direct-start-firefox-in-box.173/post-506)
- fixed taskbar not showing with persistent box border in full screen [post474](https://forum.xanasoft.com/threads/taskbar-problems-when-using-sandboxie-in-windows-11.224/post-474)
- fixed box border not spanning across multiple monitors [#1512](https://github.com/sandboxie-plus/Sandboxie/issues/1512)
- fixed issues with border when using DPI scaling [#1506](https://github.com/sandboxie-plus/Sandboxie/issues/1506)
- fixed DPI issues with Qt [#1368](https://github.com/sandboxie-plus/Sandboxie/issues/1368)
- fixed issue with bright flashing on window creation when in dark mode [#1231](https://github.com/sandboxie-plus/Sandboxie/issues/1231)
- fixed issues with the PortableRootDir setting [#1509](https://github.com/sandboxie-plus/Sandboxie/issues/1509)
- fixed issue with the settings window crashing when the driver was not connected
- fixed DPI issues with Finder Tool [#912](https://github.com/sandboxie-plus/Sandboxie/issues/912)
- fixed another issue with reused process IDs [#1547](https://github.com/sandboxie-plus/Sandboxie/issues/1547)
- fixed issue introduced in 1.0.6 related to SeAccessCheckByType [#1548](https://github.com/sandboxie-plus/Sandboxie/issues/1548)



## [1.0.7 / 5.55.7] - 2022-01-06

### Added
- added option "CreateToken=y" to create a new token instead of repurposing an existing one [EXPERIMENTAL]
- added option "DisableRTBlacklist=y" allowing to disable the hardcoded runtime class blacklist
- added new template "DeviceSecurity" to lock down access to device drivers on the system
  - Note: this template requires RuleSpecificity being available to work properly
- added option to set a custom INI editor in the Plus UI [#1475](https://github.com/sandboxie-plus/Sandboxie/issues/1475)
- added option "LingerLeniency=n" to solve issue [#997](https://github.com/sandboxie-plus/Sandboxie/issues/997)

### Changed
- reworked syscall invocation code in the driver
  - Win32k hooking is now compatible with HVCI [#1483](https://github.com/sandboxie-plus/Sandboxie/issues/1483)

### Fixed
- fixed memory leak in driver (conf_user.c)
- fixed issue with file renaming in open paths introduced in 1.0.6
- fixed issue causing Chromium browsers not closing properly [#1496](https://github.com/sandboxie-plus/Sandboxie/issues/1496)
- fixed issue with Start.exe [#1517](https://github.com/sandboxie-plus/Sandboxie/issues/1517) [#1516](https://github.com/sandboxie-plus/Sandboxie/issues/1516)
- fixed SandMan issue with reused process IDs
- fixed KmdUtil sometimes not properly terminating the driver [#1493](https://github.com/sandboxie-plus/Sandboxie/issues/1493)

### Removed
- removed OpenToken as it is only a shorthand for UnrestrictedToken=y and UnfilteredToken=y set together



## [1.0.6 / 5.55.6] - 2021-12-31

### Added
- replaced "Open with" with a Sandboxie dialog to work on Windows 10 [#1138](https://github.com/sandboxie-plus/Sandboxie/issues/1138)
- added ability to run Win32 store apps in Application Compartment mode (requires COM to be open in Windows 11)
  - Note: this does not mean UWP store apps, just regular Win32 apps packaged to be deployed via the store
- added new debug options "UnstrippedToken=y" and "KeepUserGroup=y"
- added double-click to recover files and folders in recovery window [#1466](https://github.com/sandboxie-plus/Sandboxie/issues/1466)
- added Ukrainian language on Plus UI (by SuperMaxusa) [#1488](https://github.com/sandboxie-plus/Sandboxie/pull/1488)

### Changed
- "UseSbieWndStation=y" is now the default behaviour [#1442](https://github.com/sandboxie-plus/Sandboxie/issues/1442)
- disabled Win32k hooking when HVCI is enabled due to an incompatibility (BSoD) [#1483](https://github.com/sandboxie-plus/Sandboxie/issues/1483)

### Fixed
- fixed box initialisation issue in privacy mode [#1469](https://github.com/sandboxie-plus/Sandboxie/issues/1469)
- fixed issue with shortcuts creation introduced in a recent build [#1471](https://github.com/sandboxie-plus/Sandboxie/issues/1471)
- fixed various issues in Privacy Enhanced boxes and rule specificity
- fixed issue with SeAccessCheckByType and alike
- fixed issues with Win32k hooking on 32-bit Windows [#1479](https://github.com/sandboxie-plus/Sandboxie/issues/1479)

### Removed
- removed obsolete SkyNet rootkit detection from 32-bit build



## [1.0.5 / 5.55.5] - 2021-12-25

### Added
- sandbox top level exception handler to create crash dumps
  - it can be enabled per process or globally using "EnableMiniDump=process.exe,y" or "EnableMiniDump=y" respectively
  - the dump flags can be set as hex with "MiniDumpFlags=0xAABBCCDD"
  - a preselected flag set for a verbose dump can be set with "MiniDumpFlags=Extended"
  - Note: dump files created with the EnableMiniDump option are located at: `C:\Sandbox\%USER%\%SANDBOX%`
- added template support for Osiris and Slimjet browsers (by Dyras) [#1454](https://github.com/sandboxie-plus/Sandboxie/pull/1454)

### Changed
- improved SbieDll initialisation
- doubled size of Name_Buffer_Depth [#1342](https://github.com/sandboxie-plus/Sandboxie/issues/1342)
- improved text filter in the templates view [#1456](https://github.com/sandboxie-plus/Sandboxie/issues/1456)

### Fixed
- fixed issue with forced process display [#1447](https://github.com/sandboxie-plus/Sandboxie/issues/1447)
- fixed crash issue with GetClassName [#1448](https://github.com/sandboxie-plus/Sandboxie/issues/1448)
- fixed minor UI issue [#1382](https://github.com/sandboxie-plus/Sandboxie/issues/1382)
- fixed UI language preset issue [#1348](https://github.com/sandboxie-plus/Sandboxie/issues/1348)
- fixed grouping issues in SandMan UI [#1358](https://github.com/sandboxie-plus/Sandboxie/issues/1358)
- fixed issue with EnableWin32kHooks [#1458](https://github.com/sandboxie-plus/Sandboxie/issues/1458)

### Installers re-released with the following fix:
- fixed regression when launching Office apps [#1468](https://github.com/sandboxie-plus/Sandboxie/issues/1468)



## [1.0.4 / 5.55.4] - 2021-12-20

### Added
- mechanism to hook Win32 system calls now also works for 32-bit applications running under WoW64
- added customisation to Win32k hooking mechanism, as by default only GdiDdDDI* hooks are installed
  - you can force the installation of other hooks by specifying them with "EnableWin32Hook=..."
  - or disable the installation of the default hooks with "DisableWin32Hook=..."
  - please note that some Win32k hooks may cause BSoDs or undefined behaviour (!)
  - the most obviously problematic Win32k hooks are blacklisted, this can be bypassed with "IgnoreWin32HookBlacklist=y"
- added debug option "AdjustBoxedSystem=n" to disable the adjustment of service ACLs running with a system token
- added "NoUACProxy=y" option together with the accompanying template, in order to disable UAC proxy
  - Note: boxes configured in compartment mode activate this template by default
- added UI option to change default RpcMgmtSetComTimeout preset
- added Plus installer option to start the default browser under Sandboxie through a desktop shortcut
- added more entries to the Plus installer (current translations on [Languages.iss](https://github.com/sandboxie-plus/Sandboxie/blob/master/Installer/Languages.iss) file need to be updated)

### Changed
- "EnableWin32kHooks=y" is now enabled by default, as no issues were reported in 1.0.3
  - Note: currently only the GdiDdDDI* hooks are applied, required for Chromium HW acceleration
- cleaned up low-level hooking code
- "RunRpcssAsSystem=y" is now auto applied for sandboxes in Application Compartment mode when "RunServicesAsSystem=y" or "MsiInstallerExemptions=y" are present

### Fixed
- fixed RPC handling in case a requested open service is not running [#1443](https://github.com/sandboxie-plus/Sandboxie/issues/1443)
- fixed a hooking issue with NdrClientCall2 in 32-bit applications
- fixed issue with start directory to run sandboxed when using SandMan [#1436](https://github.com/sandboxie-plus/Sandboxie/issues/1436)
- fixed issue with recovering from network share locations [#1435](https://github.com/sandboxie-plus/Sandboxie/issues/1435)



## [1.0.3 / 5.55.3] - 2021-12-12

### Added
- added mechanism to hook Win32k system calls on Windows 10 and later, this should resolve the issue with Chromium HW acceleration [EXPERIMENTAL]
  - Note: this mechanism does not, yet, work for 32-bit applications running under WoW64
  - to enable it, add "EnableWin32kHooks=y" to the global INI section, this feature is highly experimental (!)
  - the hooks will be automatically applied to Chromium GPU processes
  - to force Win32k hooks for all processes in a selected box, add "AlwaysUseWin32kHooks=program.exe,y" [#1261](https://github.com/sandboxie-plus/Sandboxie/issues/1261) [#1395](https://github.com/sandboxie-plus/Sandboxie/issues/1395)

### Fixed
- fixed bug in GetVersionExW making "OverrideOsBuild=..." not working [#605](https://github.com/sandboxie-plus/Sandboxie/issues/605) [#1426](https://github.com/sandboxie-plus/Sandboxie/issues/1426)
- fixed issue with some UTF-8 characters when used in the INI file
- fixed isolation issue with Virtual Network Editor [#1102](https://github.com/sandboxie-plus/Sandboxie/issues/1102)



## [1.0.2 / 5.55.2] - 2021-12-08

### Fixed
- fixed recovery window not refreshing count on reload [#1402](https://github.com/sandboxie-plus/Sandboxie/issues/1402)
- fixed printing issue introduced in 1.0.0 [#1397](https://github.com/sandboxie-plus/Sandboxie/issues/1397)
- fixed issues with CreateProcess function [#1408](https://github.com/sandboxie-plus/Sandboxie/issues/1408)



## [1.0.1 / 5.55.1] - 2021-12-06

### Added
- added checkboxes to most major box options lists
- added SumatraPDF templates (by Dyras) [#1391](https://github.com/sandboxie-plus/Sandboxie/pull/1391)

### Changed
- rolled back change to "OpenClsid=..." handling
- made all major lists in the box options editable

### Fixed
- fixed issue with read only paths introduced in 1.0.0
- fixed BSoD issue introduced in the 1.0.0 build [#1389](https://github.com/sandboxie-plus/Sandboxie/issues/1389)
- fixed multiple BITS notifications while running sandboxed Chromium browsers (by isaak654) [ca320ec](https://github.com/sandboxie-plus/Sandboxie/commit/ca320ecc17180ff09a67bdefc524b30cf3540c08) [#1081](https://github.com/sandboxie-plus/Sandboxie/issues/1081)
- fixed executables selection for Run Menu entries (by isaak654) [#1379](https://github.com/sandboxie-plus/Sandboxie/issues/1379)
- fixed SetCursorPos and ClipCursor ignoring DPI awareness (by alvinhochun) [#1394](https://github.com/sandboxie-plus/Sandboxie/pull/1394)

### Removed
- removed Virtual Desktop Manager template (by isaak654) [d775807](https://github.com/sandboxie-plus/Sandboxie/commit/d7758071f6930539c4e1f236297b4cfa332346ad) [#1326](https://github.com/sandboxie-plus/Sandboxie/discussions/1326)



## [1.0.0 / 5.55.0] - 2021-11-17

### Added
- added Privacy Enhanced mode, sandboxes with "UsePrivacyMode=y" will not allow read access to locations containing user data
  - all locations except generic Windows system paths will need to be opened explicitly for read and/or write access
  - using "NormalFilePath=...", "NormalKeyPath=...", "NormalIpcPath=..." allows to open locations to be readable and sandboxed
- added new Application Compartment mode of operation, it is enabled by adding "NoSecurityIsolation=y" to the sandbox config
  - in this mode, security is traded in for compatibility, it should not be used for untrusted applications
  - Note: in this mode, file and registry filtering are still in place, hence processes run without administrative privileges
  - it is reasonably safe, all filtering can be disabled with "NoSecurityFiltering=y"
- added use of ObRegisterCallbacks to filter object creation and duplication [EXPERIMENTAL]
  - this filtering is independent from the regular SbieDrv's syscall-based filtering, hence it also applies to Application Compartments
  - with it enabled, an application running in a compartment will not be able to manipulate processes running outside the sandbox
  - Note: this feature improves the security of non-isolated Application Compartment sandboxes
  - to enable this feature, set "EnableObjectFiltering=y" in the global section and reload the driver
  - when globally activated, the filtering can be disabled for individual boxes with "DisableObjectFilter=y"
- added "DontOpenForBoxed=n", this option disables the discrimination of boxed processes for open file and open key directives
  - this behaviour does not really improve security anyway, but may be annoying, also Application Compartments always disable this
- added setting to entirely open access to the COM infrastructure

### Changed
- reworked the resource access path matching mechanism to optionally apply more specific rules over less specific ones
  - for example "OpenFilePath=C:\User\Me\AppData\Firefox takes precedence over "WriteFilePath=C:\User\Me\"
  - to enable this new behaviour, add "UseRuleSpecificity=y" to your Sandboxie.ini, this behaviour is always enabled in Privacy Enhanced mode
  - added "NormalFilePath=..." to restore default Sandboxie behaviour on a given path
  - added "OpenConfPath=...", which similarly to "OpenPipePath=..." is a "OpenKeyPath=..." variant which applies to executables located in the sandbox
- removed option to copy a box during creation, instead the box context menu offers a duplication option
- reworked the box creation dialog to offer new box types

### Fixed
- fixed SBIE1401 notification during Sandboxie Plus uninstall (by mpheath) [68fa37d](https://github.com/sandboxie-plus/Sandboxie/commit/68fa37d45be2be3565917d0de097709b7aa009e0)
- fixed memory leak in driver handling FLT_FILE_NAME_INFORMATION (by Therzok) [#1371](https://github.com/sandboxie-plus/Sandboxie/pull/1371)



## [0.9.8d / 5.53.3] - 2021-11-01

### Added
- added checkbox if the user wants SandMan.exe to be started after installation [#1318](https://github.com/sandboxie-plus/Sandboxie/issues/1318)
- added template for Windows 10 virtual desktop manager [#1326](https://github.com/sandboxie-plus/Sandboxie/discussions/1326)

### Changed
- "OpenClsid=..." is no longer restricted to CLSCTX_LOCAL_SERVER execution contexts only
  - this allows to run objects with the CLSCTX_INPROC_SERVER flag in the COM helper service
- in the trace view, now multiple types can be selected at once
- a few Plus UI entries were made translatable (by gexgd0419) [#1320](https://github.com/sandboxie-plus/Sandboxie/pull/1320)
- changed default "terminate all boxed processes" key to Shift+Pause (by isaak654) [#1337](https://github.com/sandboxie-plus/Sandboxie/issues/1337)

### Fixed
- fixed INI writing issue with SbieCtrl and the new INI handling mechanism [#1331](https://github.com/sandboxie-plus/Sandboxie/issues/1331)
- fixed issue with trace log filtering
- fixed space issue about German language on Plus installer (by mpheath) [#1333](https://github.com/sandboxie-plus/Sandboxie/issues/1333)
- restored Waterfox phishing template entries with a proper fix (by APMichael) [#1334](https://github.com/sandboxie-plus/Sandboxie/issues/1334)



## [0.9.8c / 5.53.2] - 2021-10-24

### Added
- added explicit lines on Plus installer to delete empty shell registry keys at uninstall time (by mpheath) [3f661a8](https://github.com/sandboxie-plus/Sandboxie/commit/3f661a8d49137b6d2c3e00757952c71b0df11e4d)

### Fixed
- fixed template sections not showing in editor [#1287](https://github.com/sandboxie-plus/Sandboxie/issues/1287)
- fixed autodelete box content broken in the previous build [#1296](https://github.com/sandboxie-plus/Sandboxie/issues/1296) [#1324](https://github.com/sandboxie-plus/Sandboxie/issues/1324)
- fixed crash in "Browse Content" window [#1313](https://github.com/sandboxie-plus/Sandboxie/issues/1313)
- fixed issue with icon resolution [#1310](https://github.com/sandboxie-plus/Sandboxie/issues/1310)
- fixed invalid "No Inet" status in the status column [#1312](https://github.com/sandboxie-plus/Sandboxie/issues/1312)
- fixed Windows Explorer search box not working (by isaak654) [#1002](https://github.com/sandboxie-plus/Sandboxie/issues/1002)
- fixed Waterfox phishing template (by Dyras) [#1309](https://github.com/sandboxie-plus/Sandboxie/pull/1309)
- fixed issue with Chinese translation files on Plus installer (by mpheath) [#1317](https://github.com/sandboxie-plus/Sandboxie/issues/1317)
- fixed autorun registry key path on Plus installer (by mpheath) [abd2d44](https://github.com/sandboxie-plus/Sandboxie/commit/abd2d44cd6f305da956ad70c7481cb1256efff24)
- fixed memory corruption in SbieSvc.exe



## [0.9.8b / 5.53.1] - 2021-10-19

### Added
- added ability to save trace log to file on Plus UI
- added French language on Plus UI (by clexanis) [#1155](https://github.com/sandboxie-plus/Sandboxie/issues/1155)

### Changed
- network traffic trace is now properly logged to the driver log instead of to the kernel debug log
- Plus installer will autostart SandMan.exe after install to fix a taskbar icon issue [#post-3040211](https://www.wilderssecurity.com/threads/sandboxie-plus-0-9-7-test-build.440906/page-4#post-3040211)
- Classic installer will show the license agreement when updating [#1187](https://github.com/sandboxie-plus/Sandboxie/issues/1187)

### Fixed
- fixed template sections not showing in editor [#1287](https://github.com/sandboxie-plus/Sandboxie/issues/1287)
- fixed issue with app ID resulting in some apps showing two button groups in the taskbar [#1101](https://github.com/sandboxie-plus/Sandboxie/issues/1101)
- fixed issue with maximum INI value length on Plus UI [#1293](https://github.com/sandboxie-plus/Sandboxie/issues/1293)
- fixed issue handling an empty Sandboxie.ini that got introduced recently [#1292](https://github.com/sandboxie-plus/Sandboxie/issues/1292)
- fixed issue with "SpecialImages" template (by Coverlin) [#1288](https://github.com/sandboxie-plus/Sandboxie/issues/1288) [#1289](https://github.com/sandboxie-plus/Sandboxie/issues/1289)
- fixed issue with box emptying [#1296](https://github.com/sandboxie-plus/Sandboxie/issues/1296)
- fixed issues with some languages [#1304](https://github.com/sandboxie-plus/Sandboxie/issues/1304)
- fixed issue with mounted directories [#1302](https://github.com/sandboxie-plus/Sandboxie/issues/1302)
- added missing translation for Qt libraries [#1305](https://github.com/sandboxie-plus/Sandboxie/issues/1305)
- fixed issue with Windows compatibility assistant [#1265](https://github.com/sandboxie-plus/Sandboxie/issues/1265)
- fixed issue with specific process image settings [#1307](https://github.com/sandboxie-plus/Sandboxie/issues/1307)



## [0.9.8 / 5.53.0] - 2021-10-15

### Added
- added debug switch to disable Sbie console redirection "NoSandboxieConsole=y"
  - Note: this was previously part of "NoSandboxieDesktop=y"
- added Sbie+ version to the log [#1277](https://github.com/sandboxie-plus/Sandboxie/issues/1277)
- added uninstall clean-up of extra files for the Plus installer (by mpheath) [#1235](https://github.com/sandboxie-plus/Sandboxie/pull/1235)
- added set language for SandMan for the Plus installer (by mpheath) [#1241](https://github.com/sandboxie-plus/Sandboxie/issues/1241)
- added EventLog messages with SbieMsg.dll for the Plus installer (by mpheath)
- group expansion state is now saved
- added additional filters to the trace tab
- added a new section [DefaultTemplates] in Templates.ini which contains mandatory templates that are always applied [0c9ecb0](https://github.com/sandboxie-plus/Sandboxie/commit/0c9ecb084286821c0db7436c41ef99e3b9daca76#diff-965721e9c3f2350b16f4acb47d3fb75654976f0dbb4da3c507d0eaff16a4f5f2)

### Changed
- reworked and extended RPC logging
- reintroduced the "UseRpcMgmtSetComTimeout=some.dll,n" setting to be used when no "RpcPortBinding" entry is specified
  - this allows to enable/disable out of box RPC binding independently from the timeout setting
- the "BoxNameTitle" value can now be set explicitly on a per image name basis [#1190](https://github.com/sandboxie-plus/Sandboxie/issues/1190)

### Fixed
- fixed inability to delete read-only files from the sandboxed Windows Explorer [#1237](https://github.com/sandboxie-plus/Sandboxie/issues/1237)
- fixed wrong recovery target in Plus UI [#1274](https://github.com/sandboxie-plus/Sandboxie/issues/1274)
- fixed SBIE2101 issue introduced with 0.9.7a [#1279](https://github.com/sandboxie-plus/Sandboxie/issues/1279)
- fixed sorting in the box picker window [#1269](https://github.com/sandboxie-plus/Sandboxie/issues/1269)
- fixed tray refresh issue [#1250](https://github.com/sandboxie-plus/Sandboxie/issues/1250)
- fixed tray activity display [#1221](https://github.com/sandboxie-plus/Sandboxie/issues/1221)
- fixed recovery window not displaying in taskbar [#1195](https://github.com/sandboxie-plus/Sandboxie/issues/1195)
- fixed dark theme preset not updating in real time [#1270](https://github.com/sandboxie-plus/Sandboxie/issues/1270)
- fixed Microsoft Edge complaining about "FakeAdminRights=y" [#1271](https://github.com/sandboxie-plus/Sandboxie/issues/1271)
- fixed issue with using local template in the global section [#1212](https://github.com/sandboxie-plus/Sandboxie/issues/1212)
- fixed issue with git.exe from MinGW freezing [#1238](https://github.com/sandboxie-plus/Sandboxie/issues/1238)
- fixed issue with search highlighting in dark mode

### Removed
- removed the ability to sort the trace log as it took too much CPU



## [0.9.7e / 5.52.5] - 2021-10-09

### Changed
- reworked the settings handling once again, now the driver maintains the order when enumerating, but for good performance there is a Hash Map held in parallel for quick exact lookups



## [0.9.7d / 5.52.4] - 2021-10-06

### Fixed
- fixed yet another INI issue with the SbieCtrl



## [0.9.7c / 5.52.3] - 2021-10-05

### Fixed
- fixed yet another handling bug with SbieApi_EnumBoxesEx



## [0.9.7b / 5.52.2] - 2021-10-04

### Fixed
- fixed issue about loading a non-Unicode Sandboxie.ini that was introduced in the previous build



## [0.9.7 / 5.52.1] - 2021-10-02

### Added
- added forced process indicator to process status column [#1174](https://github.com/sandboxie-plus/Sandboxie/issues/1174)
- added "SbieTrace=y" option to trace the interaction between Sandboxie processes and Sandboxie core components
- when initialising an empty sandbox, MSI debug keys are set to generate the debug output of MSI installer service
- added "DisableComProxy=y" allowing to disable COM proxying through the service
- added "ProcessLimit=..." which allows limiting the maximum number of processes in a sandbox [#1230](https://github.com/sandboxie-plus/Sandboxie/issues/1230)
- added missing IPC logging

### Changed
- reworked SbieSvc INI server to allow settings caching and greatly improve performance
  - Now comments in the Sandboxie.ini are being preserved as well as the order of all entries
- enabled configuration section list replacement with a hash map to improve configuration performance
- improved progress and status messages for the Plus installer (by mpheath) [#1168](https://github.com/sandboxie-plus/Sandboxie/pull/1168)
- reworked RpcSs start mechanics, sandboxed RpcSs and DcomLaunch can now be run as system, use "RunRpcssAsSystem=y"
  - Note: this is generally not recommended for security reasons but may be needed for compatibility in some scenarios
- reworked WTSQueryUserToken handling to work properly in all scenarios
- reworked configuration value list to use a hash table for better performance

### Fixed
- fixed Plus upgrade install in Windows 7 (by mpheath) [#1194](https://github.com/sandboxie-plus/Sandboxie/pull/1194)
- fixed custom autoexec commands being executed on each box start instead of only during the initialisation
- fixed a design issue limiting the maximum amount of processes per sandbox to 511
- fixed handle leaks in the lingering process monitor mechanism
- fixed issue with opening device paths like "\\??\\FltMgr"
- fixed build issue with an explicit FileDigestAlgorithm option for driver sign (by isaak654) [#1210](https://github.com/sandboxie-plus/Sandboxie/pull/1210)
- fixed issue with resource access log sometimes getting corrupted
- fixed issue with Microsoft Office Click-to-Run [#428](https://github.com/sandboxie-plus/Sandboxie/issues/428) [#882](https://github.com/sandboxie-plus/Sandboxie/issues/882)

### Removed
- removed support for Microsoft EMET (Enhanced Mitigation Experience Toolkit), as it was EOL in 2018
- removed support for Messenger Plus! Live, as MSN Messenger is EOL since 2013
- disabled Turkish language on Plus UI for inactivity (by isaak654) [#1215](https://github.com/sandboxie-plus/Sandboxie/pull/1215)



## [0.9.6 / 5.51.6] - 2021-09-12

### Added
- added ability to rename groups [#1152](https://github.com/sandboxie-plus/Sandboxie/issues/1152)
- added ability to define a custom order for the sandboxes, they can be moved by using the move context menu, or holding Alt + Arrow Key
- added recovery to list to the recovery window: [#988](https://github.com/sandboxie-plus/Sandboxie/issues/988)
- added finder to the recovery window

### Changed
- updated the BlockPort rule inside Template_BlockPorts to the new NetworkAccess format (by isaak654) [#1162](https://github.com/sandboxie-plus/Sandboxie/pull/1162)
- default for immediate recovery behaviour is now to show the recovery window instead of using the notifications window [#988](https://github.com/sandboxie-plus/Sandboxie/issues/988)
- the new run dialog now requires a double-click [#1171](https://github.com/sandboxie-plus/Sandboxie/issues/1171)
- reworked the recovery window

### Fixed
- fixed issue with create group menu [#1151](https://github.com/sandboxie-plus/Sandboxie/issues/1151)
- fixed issue that caused a box to lose its group association when renaming
- fixed issue with Thunderbird 91+ [#1156](https://github.com/sandboxie-plus/Sandboxie/issues/1156)
- fixed an issue with file disposition handling [#1161](https://github.com/sandboxie-plus/Sandboxie/issues/1161)
- fixed issue with Windows 11 22449.1000 [#1164](https://github.com/sandboxie-plus/Sandboxie/issues/1164)
- fixed SRWare Iron template (by Dyras) [#1146](https://github.com/sandboxie-plus/Sandboxie/pull/1146)
- fixed label positioning in Classic UI (by isaak654) [#1088](https://github.com/sandboxie-plus/Sandboxie/issues/1088)
- fixed an old issue that occurred when only an asterisk was set as path [#971](https://github.com/sandboxie-plus/Sandboxie/issues/971)



## [0.9.5 / 5.51.5] - 2021-08-30

### Added
- added option to run a sandbox in [session 0](https://techcommunity.microsoft.com/t5/ask-the-performance-team/application-compatibility-session-0-isolation/ba-p/372361)
  - Note: the processes then have a system token, hence it's recommended to enable "DropAdminRights=y"
- if the UI is run with admin privileges, it can terminate sandboxed processes in other sessions now
- added "StartSystemBox=" option to auto-run a box on Sbie start/system boot in session 0
  - Note: box start is done by issuing Start.exe /box:[name] auto_run
- add Start.exe auto_run command to start all sandboxed auto-start locations
- add Start.exe /keep_alive command line switch which keeps a process running in the box until it gracefully terminates
- added "StartCommand=" which starts a complex command through Start.exe on box startup
- added menu option to start regedit and load the box's registry key
- added system tray option in the Plus UI to show Classic icon [#963](https://github.com/sandboxie-plus/Sandboxie/issues/963#issuecomment-903933535)

### Changed
- changed command prompt icon and string from "Terminal" to "Command Prompt" [#1135](https://github.com/sandboxie-plus/Sandboxie/issues/1135)
- reworked box menu layout

### Fixed
- fixed driver compatibility with Windows Server 2022 (build 20348) [#1143](https://github.com/sandboxie-plus/Sandboxie/issues/1143)
- fixed issue with creating shortcuts [#1134](https://github.com/sandboxie-plus/Sandboxie/issues/1134)

### Installers re-released on 2021-08-31 with the following fix:
- fixed KmdUtil warning 1061 after Plus upgrade (by mpheath) [#968](https://github.com/sandboxie-plus/Sandboxie/issues/968) [#1139](https://github.com/sandboxie-plus/Sandboxie/issues/1139)



## [0.9.4 / 5.51.4] - 2021-08-22

### Added
- added clear commands to log submenus [#391](https://github.com/sandboxie-plus/Sandboxie/issues/391)
- added option to disable process termination prompt [#514](https://github.com/sandboxie-plus/Sandboxie/issues/514)
- added "Options/InstantRecovery" setting to Sandboxie-Plus.ini to use the recovery window instead of the notification pop-up [#988](https://github.com/sandboxie-plus/Sandboxie/issues/988)
- added ability to rename a non-empty sandbox [#1100](https://github.com/sandboxie-plus/Sandboxie/issues/1100)
- added ability to remove a non-empty sandbox
- added file browser window to SandMan UI to cover the file-view functionality of SbieCtrl [#578](https://github.com/sandboxie-plus/Sandboxie/issues/578)

### Changed
- generic errors in Sbie UI now show the status code as hex and provide a string description when available

### Fixed
- fixed "del" shortcut to terminate a process not always working
- fixed group display issue [#1094](https://github.com/sandboxie-plus/Sandboxie/issues/1094)
- fixed issue when using "Run Sandboxed" on a file that is already located in a sandbox [#1099](https://github.com/sandboxie-plus/Sandboxie/issues/1099)



## [0.9.3 / 5.51.3] - 2021-08-08

> Read the developer's notes about the new [WFP functionality](https://github.com/sandboxie-plus/Sandboxie/releases/tag/0.9.3).

### Added
- ability to use the "Run Unsandboxed" option with Sandboxie links [#614](https://github.com/sandboxie-plus/Sandboxie/issues/614)

### Fixed
- fixed "Run Outside Sandbox" issue on Classic builds [#614](https://github.com/sandboxie-plus/Sandboxie/issues/614#issuecomment-894710466)
- fixed open template does not load the edit tab [#1054](https://github.com/sandboxie-plus/Sandboxie/issues/1054#issuecomment-893001316)
- fixed issue with "explore sandboxed" [#972](https://github.com/sandboxie-plus/Sandboxie/issues/972)
- fixed start directory for sandboxed processes [#1071](https://github.com/sandboxie-plus/Sandboxie/issues/1071)
- fixed issue with language auto-detection [#1018](https://github.com/sandboxie-plus/Sandboxie/issues/1018)
- fixed issue with multiple files with the same name, by always showing the extension [#1041](https://github.com/sandboxie-plus/Sandboxie/issues/1041)
- fixed multiple program grouping issues with the SandMan UI [#1054](https://github.com/sandboxie-plus/Sandboxie/issues/1054)
- fixed "no disk" error [#966](https://github.com/sandboxie-plus/Sandboxie/issues/966)
- fixed issue with 32-bit build using qMake, the -O2 option resulted in a crash in the QSbieAPI.dll [#995](https://github.com/sandboxie-plus/Sandboxie/issues/995)
- fixed issue with UserSettings introduced in a recent build [#1054](https://github.com/sandboxie-plus/Sandboxie/issues/1054)



## [0.9.2 / 5.51.2] - 2021-08-07 (pre-release)

### Added
- added ability to reconfigure the driver, which allows enabling/disabling WFP and other features without a reload/reboot

### Changed
- reorganised and improved the settings window
- improved the tray icon, the sand colour is more yellow now

### Fixed
- fixed issue with process start handling introduced in 5.51.0 [#1063](https://github.com/sandboxie-plus/Sandboxie/issues/1063)
- fixed issue with quick recovery introduced in 5.51.0
- fixed incompatibility with CET Hardware-enforced Stack Protection on Intel 11th gen and AMD Ryzen 5XXX CPUs [#1067](https://github.com/sandboxie-plus/Sandboxie/issues/1067) [#1012](https://github.com/sandboxie-plus/Sandboxie/issues/1012)

### Removed
- commented out all Windows XP-specific support code from the driver



## [0.9.1 / 5.51.1] - 2021-07-31 (pre-release)

### Added
- added tray icon indicating broken connection to the driver if it happens
- added option to customise the tray icon
- added "DllSkipHook=some.dll" option to disable installation of hooks into selected DLLs
- added localisation support for Plus installer (by yfdyh000 and mpheath) [#923](https://github.com/sandboxie-plus/Sandboxie/pull/923)

### Changed
- reworked NtClose handling for better performance and extendibility
- improved tray box menu and list

### Fixed
- fixed issue with fake admin and some NSIS installers [#1052](https://github.com/sandboxie-plus/Sandboxie/issues/1052)
- fixed more issued with FileDispositionInformation behaviour, which resulted in bogus file deletion handling
- fixed issue with checking WFP status
- fixed issue WFP failing to initialise at boot
- fixed issue with tray sandbox options not being available just after boot
- fixed issue access changed flag not being properly set in box options [#1065](https://github.com/sandboxie-plus/Sandboxie/issues/1065)



## [0.9.0 / 5.51.0] - 2021-07-29 (pre-release)

### Added
- added support for Windows Filtering Platform (WFP) to be used instead of the device-based network blocking scheme
  - to enable this support, add 'NetworkEnableWFP=y' to the global section and reboot or reload the driver
  - to use WFP for a specific sandbox, add 'AllowNetworkAccess=n'
  - you can allow certain processes by using 'AllowNetworkAccess=program.exe,y'
  - you can also enable this policy globally by adding 'AllowNetworkAccess=n' to the global section
  - in this case you can exempt entire sandboxes by adding 'AllowNetworkAccess=y' to specific boxes
  - you can block certain processes by using 'AllowNetworkAccess=program.exe,n'
  - Note: WFP is less absolute than the old approach, using WFP will filter only TCP/UDP communication
  - restricted boxed processes will still be able to resolve domain names using the system service
  - however, they will not be able to send or receive data packets directly
  - the advantages of WFP is that filter rules can be implemented by restricting communication only to specified addresses or selected ports using "NetworkAccess=..."
- added fully functional rule-based packet filter in user mode for the case when "NetworkEnableWFP=y" is not set
  - the mechanism replaces the old "BlockPort=..." functionality
  - Note: this filter applies only to outgoing connections/traffic, for incoming traffic either the WFP mode or a third-party firewall is needed
  - like the old user mode based mechanism, malicious applications can bypass it by unhooking certain functions
  - hence it's recommended to use the kernel mode WFP-based mechanism when reliable isolation is required
- added new trace option "NetFwTrace=*" to trace the actions of the firewall components
  - please note that the driver only trace logs the kernel debug output, use DbgView.exe to log
- API_QUERY_PROCESS_INFO can now be used to get the impersonation token of a sandboxed thread
  - Note: this capability is used by TaskExplorer to allow inspecting sandbox-internal tokens
  - Note: a process must have administrative privileges to be able to use this API
- added a UI option to switch "MsiInstallerExemptions=y" on and off
  - just in case a future Windows build breaks something in the systemless mode
- added sample code for ObRegisterCallbacks to the driver
- added new debug options "DisableFileFilter=y" and "DisableKeyFilter=y" that allow to disable file and registry filtering
  - Note: these options are for testing only and disable core parts of the sandbox isolation
- added a few command line options to SandMan.exe

### Changed
- greatly improved the performance of the trace log, but it's no longer possible to log to both SandMan and SbieCtrl at the same time
- reworked process creation code to use PsSetCreateProcessNotifyRoutineEx and improved process termination

### Fixed
- added missing hook for ConnectEx function



## [0.8.9 / 5.50.9] - 2021-07-28 HotFix 2

### Fixed
- fixed issue with registering session leader



## [0.8.9 / 5.50.9] - 2021-07-28 HotFix 1

### Fixed
- fixed issue with Windows 7



## [0.8.9 / 5.50.9] - 2021-07-27

### Changed
- updated a few icons
- updated GitHub build action to use Qt 5.15.2
- improved the "full" tray icon to be more distinguishable from the "empty" one
- changed code integrity verification policies [#1003](https://github.com/sandboxie-plus/Sandboxie/issues/1003)
  - code signature is no longer required to change config, to protect presets use the existing "EditAdminOnly=y"

### Fixed
- fixed issue with systemless MSI mode introduced in the last build
- fixed MSI installer not being able to create the action server mechanism on Windows 11
- fixed MSI installer not working in systemless mode on Windows 11
- fixed Inno Setup script not being able to remove shell integration keys during Sandboxie Plus uninstall (by mpheath) [#1037](https://github.com/sandboxie-plus/Sandboxie/pull/1037)



## [0.8.8 / 5.50.8] - 2021-07-13

### Changed
- MSIServer no longer requires being run as system; this completes the move to not use system tokens in a sandbox by default
  - the security-enhanced option "MsiInstallerExemptions=n" is now the default behaviour

### Fixed
- fixed issue with the "explore sandboxed" command [#972](https://github.com/sandboxie-plus/Sandboxie/issues/972)
- rolled back the switch from using NtQueryKey to NtQueryObject as it seems to break Windows 10 version 1803 and older [#984](https://github.com/sandboxie-plus/Sandboxie/issues/984)
  - this change was introduced to fix [#951](https://github.com/sandboxie-plus/Sandboxie/issues/951)
  - to use NtQueryObject the option "UseObjectNameForKeys=y" can be added to Sandboxie.ini



## [0.8.7b / 5.50.7] - 2021-07-11

### Fixed
- fixed issue with boxes that had auto-delete activated introduced in the previous build [#986](https://github.com/sandboxie-plus/Sandboxie/issues/986)



## [0.8.7 / 5.50.7] - 2021-07-10

### Added
- added option to always auto-pick the DefaultBox [#959](https://github.com/sandboxie-plus/Sandboxie/issues/959)
  - when this option is enabled, the normal behaviour with a box selection dialog can be brought up by holding down CTRL
- added option to hide a sandbox from the "run in box" dialog
  - useful to avoid listing insecure compatibility test boxes for example
- added box options to system tray [#439](https://github.com/sandboxie-plus/Sandboxie/issues/439) [#272](https://github.com/sandboxie-plus/Sandboxie/issues/272)

### Changed
- changed default "terminate all boxed processes" key from Ctrl+Pause to Ctrl+Alt+Pause [#974](https://github.com/sandboxie-plus/Sandboxie/issues/974)
- Start.exe no longer links in unused MFC code, which reduced its file size from over 2.5 MB to below 250 KB
- updated the main SandMan and tray icon [#963](https://github.com/sandboxie-plus/Sandboxie/issues/963)
- improved the box tree-style view

### Fixed
- added additional delay and retries to KmdUtil.exe to mitigate issues when unloading the driver [#968](https://github.com/sandboxie-plus/Sandboxie/issues/968)
- fixed issue with SbieCtrl not being properly started after setup [#969](https://github.com/sandboxie-plus/Sandboxie/issues/969)
- fixed issue with "explore sandboxed" shell option [#972](https://github.com/sandboxie-plus/Sandboxie/issues/972)
- fixed issue when running SandMan elevated [#932](https://github.com/sandboxie-plus/Sandboxie/issues/932)
- fixed new box selection dialog showing disabled boxes
- fixed issue updating box active status

### Removed
- removed Online Armor support as this product is deprecated since 2016



## [0.8.6 / 5.50.6] - 2021-07-07

### Added
- added LibreWolf template (by Dyras) [#929](https://github.com/sandboxie-plus/Sandboxie/pull/929)

### Fixed
- fixed performance bug introduced in 0.8.5



## [0.8.5 / 5.50.5] - 2021-07-06

### Added
- added global hotkey to terminate all sandboxed processes (default: Ctrl+Pause)
- the "Run Sandboxed" dialog can now be handled by the SandMan UI
- added "AllowBoxedJobs=y" allowing boxed processes to use nested jobs on Windows 8 and later
  - Note: this allows Chrome and other programs to use the job system for additional isolation
- added Librewolf.exe to the list of Firefox derivatives [#927](https://github.com/sandboxie-plus/Sandboxie/issues/927)
- added run regedit sandboxed menu command
- added new support settings tab to SandMan UI for updates and news
- added code integrity verification to Sbie service and UI
- added template for Vivaldi Notes (by isaak654) [#948](https://github.com/sandboxie-plus/Sandboxie/issues/948)

### Changed
- replaced the Process List used by the driver with a much faster Hash Map implementation
  - Note: this change provides an almost static system call speed of 1.2µs regardless of the running process count
  - the old list, with 100 programs running required 4.5µs; with 200: 12µs; and with 300: 18µs per syscall
  - Note: some of the slowdown was also affecting non-sandboxed applications due to how the driver handles certain callbacks
- replaced the per-process Thread List used by the driver with a much faster Hash Map implementation
- replaced configuration section list with a hash map to improve configuration performance, and increased line limit to 100000
  - not yet enabled in production build
- the presence of the default box is only checked on connect
- the portable directory dialog now shows the directory [#924](https://github.com/sandboxie-plus/Sandboxie/issues/924)
- when terminated, boxed processes now try terminating the job object first
- the driver now can terminate problematic processes by default without the help of the service
- the box delete routine now retries up to 10 times, see [#954](https://github.com/sandboxie-plus/Sandboxie/issues/954)
- replaced the Process List used by the service with a much faster Hash Map implementation
- replaced the per-process Thread List used by the service with a much faster Hash Map implementation

### Fixed
- fixed faulty initialisation in SetServiceStatus (by flamencist) [#921](https://github.com/sandboxie-plus/Sandboxie/issues/921)
- fixed buttons position in Classic UI settings (by isaak654) [#914](https://github.com/sandboxie-plus/Sandboxie/issues/914)
- fixed missing password length check in the SandMan UI [#925](https://github.com/sandboxie-plus/Sandboxie/issues/925)
- fixed issues opening job objects by name
- fixed missing permission check when reopening job object handles (thanks Diversenok)
- fixed issue with some Chromium 90+ hooks affecting the display of PDFs in derived browsers [#930](https://github.com/sandboxie-plus/Sandboxie/issues/930) [#817](https://github.com/sandboxie-plus/Sandboxie/issues/817)
- fixed issues with reconnecting broken LPC ports used for communication with SbieSvc
- fixed minor setting issue [#957](https://github.com/sandboxie-plus/Sandboxie/issues/957)
- fixed minor UI issue with resource access COM settings [#958](https://github.com/sandboxie-plus/Sandboxie/issues/958)
- fixed an issue with NtQueryKey using NtQueryObject instead [#951](https://github.com/sandboxie-plus/Sandboxie/issues/951)
- fixed crash in key.c when failing to resolve key paths
- added workaround for topmost modality issue [#873](https://github.com/sandboxie-plus/Sandboxie/issues/873)
  - the notification window is not only topmost for 5 seconds
- fixed an issue deleting directories introduced in 5.49.5
- fixed an issue when creating box copies

### Removed
- removed switch for "BlockPassword=n" as it does not seem to be working [#938](https://github.com/sandboxie-plus/Sandboxie/issues/938)
  - it's recommended to use "OpenSamEndpoint=y" to allow password changes in Windows 10



## [0.8.2 / 5.50.2] - 2021-06-15

### Changed
- split anti-phishing rules per browser (by isaak654) [#910](https://github.com/sandboxie-plus/Sandboxie/pull/910)

### Fixed
- properly fixed an issue with Driver Verifier and user handles [#906](https://github.com/sandboxie-plus/Sandboxie/issues/906)
- fixed an issue with CreateWindow function introduced with 0.8.0
- fixed issue with outdated BoxDisplayOrder entries being retained [#900](https://github.com/sandboxie-plus/Sandboxie/issues/900)



## [0.8.1 / 5.50.1] - 2021-06-14

### Fixed
- fixed an issue with Driver Verifier and user handles
- fixed driver memory leak of FLT_FILE_NAME_INFORMATION objects
- fixed broken clipboard introduced in 5.50.0 [#899](https://github.com/sandboxie-plus/Sandboxie/issues/899)
- fixed DcomLaunch issue on Windows 7 32-bit introduced in 5.50.0 [#898](https://github.com/sandboxie-plus/Sandboxie/issues/898)



## [0.8.0 / 5.50.0] - 2021-06-13

### Added
- normally Sandboxie applies "Close...=!<program>,..." directives to non-excluded images if they are located in a sandbox
  - added 'AlwaysCloseForBoxed=n' to disable this behaviour as it may not be always desired, and it doesn't provide extra security
- added process image information to SandMan UI
- localised template categories in the Plus UI [#727](https://github.com/sandboxie-plus/Sandboxie/issues/727)
- added "DisableResourceMonitor=y" to disable resource access monitor for selected boxes [#886](https://github.com/sandboxie-plus/Sandboxie/issues/886)
- added option to show trace entries only for the selected sandbox [#886](https://github.com/sandboxie-plus/Sandboxie/issues/886)
- added "UseVolumeSerialNumbers=y" that allows drive letters to be suffixed with the volume SN in the \drive\ sandbox location
  - it helps to avoid files mixed together on multiple pendrives using the same letter
  - Note: this option is not compatible with the recovery function of the Classic UI, only SandMan UI is fully compatible
- added "ForceRestart=PicoTorrent.exe" to the PicoTorrent template in order to fix a compatibility issue [#720](https://github.com/sandboxie-plus/Sandboxie/issues/720)
- added localisation support for RPC templates (by isaak654) [#736](https://github.com/sandboxie-plus/Sandboxie/issues/736)

### Changed
- portable clean-up message now has yes/no/cancel options [#874](https://github.com/sandboxie-plus/Sandboxie/issues/874)
- consolidated Proc_CreateProcessInternalW and Proc_CreateProcessInternalW_RS5 to remove duplicate code
- the ElevateCreateProcess fix, as sometimes applied by the Program Compatibility Assistant, will no longer be emulated by default [#858](https://github.com/sandboxie-plus/Sandboxie/issues/858)
  - use 'ApplyElevateCreateProcessFix=y' or 'ApplyElevateCreateProcessFix=program.exe,y' to enable it
- trace log gets disabled only when it has no entries and the logging is stopped

### Fixed
- fixed APC issue with the new global hook emulation mechanism and WoW64 processes [#780](https://github.com/sandboxie-plus/Sandboxie/issues/780) [#779](https://github.com/sandboxie-plus/Sandboxie/issues/779)
- fixed IPv6 issues with BlockPort options
- fixed an issue with CheatEngine when "OpenWinClass=*" was specified [#786](https://github.com/sandboxie-plus/Sandboxie/issues/786)
- fixed memory corruption in SbieDrv [#838](https://github.com/sandboxie-plus/Sandboxie/issues/838)
- fixed crash issue with process elevation on CreateProcess calls [#858](https://github.com/sandboxie-plus/Sandboxie/issues/858)
- fixed process elevation when running in the built-in administrator account [#3](https://github.com/sandboxie-plus/Sandboxie/issues/3)
- fixed template preview resetting unsaved entries in box options window [#621](https://github.com/sandboxie-plus/Sandboxie/issues/621)



## [0.7.5 / 5.49.8] - 2021-06-05

### Added
- clipboard access for a sandbox can now be disabled with "OpenClipboard=n" [#794](https://github.com/sandboxie-plus/Sandboxie/issues/794)

### Changed
- now the OpenBluetooth template is enabled by default for compatibility with Unity games [#799](https://github.com/sandboxie-plus/Sandboxie/issues/799)
- "PreferExternalManifest=program.exe,y" can now be set on a per-process basis

### Fixed
- fixed compiler issues with the most recent VS2019 update
- fixed issue with Vivaldi browser [#821](https://github.com/sandboxie-plus/Sandboxie/issues/821)
- fixed some issues with box options in the Plus UI [#879](https://github.com/sandboxie-plus/Sandboxie/issues/879)
- fixed some issues with hardware acceleration in Chromium based browsers [#795](https://github.com/sandboxie-plus/Sandboxie/issues/795)
- the "Stop All" command now issues "KmdUtil scandll" first to solve issues when the SbieDll.dll is in use
- workaround for Electron apps, by forcing an additional command line argument on the GPU renderer process [#547](https://github.com/sandboxie-plus/Sandboxie/issues/547) [#310](https://github.com/sandboxie-plus/Sandboxie/issues/310) [#215](https://github.com/sandboxie-plus/Sandboxie/issues/215)
- fixed issue with Software Compatibility tab that doesn't always show template names correctly [#774](https://github.com/sandboxie-plus/Sandboxie/issues/774)



## [0.7.4 / 5.49.7] - 2021-04-11

### Added
- added option to disable file migration prompt in the Plus UI with PromptForFileMigration=n [#643](https://github.com/sandboxie-plus/Sandboxie/issues/643)
- added UI options for various security isolation features
- added missing functionality to set template values in the Plus UI
- added templates for Popcorn-Time, Clementine Music Player, Strawberry Music Player, 32-bit MPC-HC (by Dyras) [#726](https://github.com/sandboxie-plus/Sandboxie/pull/726) [#737](https://github.com/sandboxie-plus/Sandboxie/pull/737)

### Changed
- align default settings of AutoRecover and Favourites to the Plus version (thanks isaak654) [#747](https://github.com/sandboxie-plus/Sandboxie/pull/747)
- list of email clients and browsers is now centralized in Dll_GetImageType
- localstore.rdf reference in Templates.ini was replaced with xulstore.json (by isaak654) [#751](https://github.com/sandboxie-plus/Sandboxie/pull/751)

### Fixed
- fixed minor issue with logging internet blocks
- fixed issue with file recovery when located on a network share [#711](https://github.com/sandboxie-plus/Sandboxie/issues/711)
- fixed UI issue with CallTrace [#769](https://github.com/sandboxie-plus/Sandboxie/issues/769)
- fixed sandbox shortcuts receiving double extension upon creation [#770](https://github.com/sandboxie-plus/Sandboxie/issues/770)
- fixed misplaced labels in the Classic UI (thanks isaak654) [#759](https://github.com/sandboxie-plus/Sandboxie/pull/759)
- fixed separator line in SbieCtrl (thanks isaak654) [#761](https://github.com/sandboxie-plus/Sandboxie/pull/761)
- fixed broken paths in The Bat! template (by isaak654) [#756](https://github.com/sandboxie-plus/Sandboxie/pull/756)
- fixed issue about media players that attempt to write unneeded media files inside the box (by Dyras) [#743](https://github.com/sandboxie-plus/Sandboxie/pull/743) [#536](https://github.com/sandboxie-plus/Sandboxie/issues/536)



## [0.7.3 / 5.49.5] - 2021-03-27

### Added
- added "UseSbieWndStation=y" to emulate CreateDesktop for selected processes, not only Firefox and Chrome [#635](https://github.com/sandboxie-plus/Sandboxie/issues/635)
- added option to drop the console host process integrity, now you can use "DropConHostIntegrity=y" [#678](https://github.com/sandboxie-plus/Sandboxie/issues/678)
- added option to easily add local templates
- added new torrent clients and media players templates (by Dyras) [#719](https://github.com/sandboxie-plus/Sandboxie/pull/719)

### Changed
- reworked window hooking mechanism to improve performance [#697](https://github.com/sandboxie-plus/Sandboxie/issues/697) [#519](https://github.com/sandboxie-plus/Sandboxie/issues/519) [#662](https://github.com/sandboxie-plus/Sandboxie/issues/662) [#69](https://github.com/sandboxie-plus/Sandboxie/issues/69) [#109](https://github.com/sandboxie-plus/Sandboxie/issues/109) [#193](https://github.com/sandboxie-plus/Sandboxie/issues/193)
  - resolves issues with file save dialogs taking 30+ seconds to open
  - this fix greatly improves the Win32 GUI performance of sandboxed processes
- reworked RPC resolver to be ini-configurable
  - the following options are now deprecated:
    - "UseRpcMgmtSetComTimeout=some.dll,n", so use "RpcPortBinding=some.dll,*,TimeOut=y"
    - "OpenUPnP=y", "OpenBluetooth=y", "OpenSmartCard=n", so use the new RPC templates instead
  - see Templates.ini for usage examples

### Fixed
- fixed process-specific hooks being applied to all processes in a given sandbox
- fixed issue with messages and templates sometimes not being properly displayed in the SandMan UI
- fixed issue with compatibility settings not being applied properly
- fixed auto delete issue that got introduced with 0.7.1 [#637](https://github.com/sandboxie-plus/Sandboxie/issues/637)
- fixed issue with NtSetInformationFile, FileDispositionInformation resulting in Opera installer failing
- fixed issue with MacType introduced in the 0.7.2 build [#676](https://github.com/sandboxie-plus/Sandboxie/issues/676)
- fixed global sandboxed windows hooks not working when window rename option is disabled
- fixed issue with saving local templates
- fixed issue when using runas to start a process that was created outside of the Sandboxie supervision [#688](https://github.com/sandboxie-plus/Sandboxie/issues/688)
  - since the runas facility is not accessible by default, this did not constitute a security issue
  - to enable runas functionality, add "OpenIpcPath=\RPC Control\SECLOGON" to your Sandboxie.ini
  - please take note that doing so may open other yet unknown issues
- fixed a driver compatibility issue with Windows 10 32-bit Insider Preview build 21337
- fixed issues with driver signature for Windows 7



## [0.7.2 / 5.49.0] - 2021-03-04

### Added
- added option to alter reported Windows version "OverrideOsBuild=7601" for Windows 7 SP1 [#605](https://github.com/sandboxie-plus/Sandboxie/issues/605)
- the trace log can now be structured like a tree with processes as root items and threads as branches

### Changed
- SandboxieCrypto now always migrates the CatRoot2 files in order to prevent locking of real files
- greatly improved trace log performance
- MSI Server can now run with the "FakeAdminRights=y" and "DropAdminRights=y" options [#600](https://github.com/sandboxie-plus/Sandboxie/issues/600)
  - special service allowance for the MSI Server can be disabled with "MsiInstallerExemptions=n"
- changed SCM access check behaviour; non-elevated users can now start services with a user token
  - elevation is now only required to start services with a system token
- reworked the trace log mechanism to be more verbose
- reworked RPC mechanism to be more flexible

### Fixed
- fixed issues with some installers introduced in 5.48.0 [#595](https://github.com/sandboxie-plus/Sandboxie/issues/595)
- fixed "add user to sandbox" in the Plus UI [#597](https://github.com/sandboxie-plus/Sandboxie/issues/597)
- FIXED SECURITY ISSUE ID-15: the HostInjectDll mechanism allowed for local privilege escalation (thanks hg421)
- Classic UI no longer allows to create a sandbox with an invalid or reserved device name [#649](https://github.com/sandboxie-plus/Sandboxie/issues/649)



## [0.7.1 / 5.48.5] - 2021-02-21

### Added
- enhanced RpcMgmtSetComTimeout handling with "UseRpcMgmtSetComTimeout=some.dll,n"
  - this option allows to specify if RpcMgmtSetComTimeout should be used or not for each individual dll
  - this setting takes precedence over hard-coded and per-process presets
  - "UseRpcMgmtSetComTimeout=some.dll" and "UseRpcMgmtSetComTimeout=some.dll,y" are equivalent
- added "FakeAdminRights=y" option that makes processes think they have admin permissions in a given box
  - this option is recommended to be used in combination with "DropAdminRights=y" to improve security
  - with "FakeAdminRights=y" and "DropAdminRights=y" installers should still work
- added RPC support for SSDP API (the Simple Service Discovery Protocol), you can enable it with "OpenUPnP=y"

### Changed
- SbieCrypto no longer triggers message 1313
- changed enum process API; now more than 511 processes per box can be enumerated (no limit)
- reorganised box settings
- made COM tracing more verbose
- "RpcMgmtSetComTimeout=y" is now again the default behaviour, it seems to cause less issues overall

### Fixed
- fixed issues with webcam access when the DevCMApi filtering is in place
- fixed issue with free download manager for 'AppXDeploymentClient.dll', so RpcMgmtSetComTimeout=y will be used by default for this one [#573](https://github.com/sandboxie-plus/Sandboxie/issues/573)
- fixed not all WinRM files were blocked by the driver, with "BlockWinRM=n" this file block can be disabled
- fixed Sandboxie Classic crash when saving any option in Sandbox Settings -> Appearance (by typpos) [#586](https://github.com/sandboxie-plus/Sandboxie/issues/586)



## [0.7.0 / 5.48.0] - 2021-02-14

### Added
- sandboxed indicator for tray icons, the tooltip now contains [#] if enabled
- the trace log buffer can now be adjusted with "TraceBufferPages=2560"
  - the value denotes the count of 4K large pages to be used; here for a total of 10 MB
- new functionality for the list finder

### Changed
- improved RPC debugging
- improved IPC handling around RpcMgmtSetComTimeout; "RpcMgmtSetComTimeout=n" is now the default behaviour
  - required exceptions have been hard-coded for specific calling DLLs
- the LogAPI library is now using Sandboxie's tracing facility to log events instead of its own pipe server

### Fixed
- FIXED SECURITY ISSUE ID-11: elevated sandboxed processes could access volumes/disks for reading (thanks hg421)
  - this protection option can be disabled by using "AllowRawDiskRead=y"
- fixed crash issue around SetCurrentProcessExplicitAppUserModelID observed with GoogleUpdate.exe
- fixed issue with Resource Monitor sort by timestamp
- fixed invalid Opera bookmarks path (by isaak654) [#542](https://github.com/sandboxie-plus/Sandboxie/pull/542)
- FIXED SECURITY ISSUE ID-12: a race condition in the driver allowed to obtain an elevated rights handle to a process (thanks typpos) [#549](https://github.com/sandboxie-plus/Sandboxie/pull/549)
- FIXED SECURITY ISSUE ID-13: "\RPC Control\samss lpc" is now filtered by the driver (thanks hg421) [#553](https://github.com/sandboxie-plus/Sandboxie/issues/553)
  - this allowed elevated processes to change passwords, delete users and alike; to disable filtering use "OpenSamEndpoint=y"
- FIXED SECURITY ISSUE ID-14: "\Device\DeviceApi\CMApi" is now filtered by the driver (thanks hg421) [#552](https://github.com/sandboxie-plus/Sandboxie/issues/552)
  - this allowed elevated processes to change hardware configuration; to disable filtering use "OpenDevCMApi=y"



## [0.6.7 / 5.47.1] - 2021-02-01

### Added
- added UI language auto-detection

### Fixed
- fixed Brave.exe now being properly recognised as Chrome-, not Firefox-based
- fixed issue introduced in 0.6.5 with recent Edge builds
  - the 0.6.5 behaviour can be set on a per-process basis using "RpcMgmtSetComTimeout=POPPeeper.exe,n"
- fixed grouping issues [#445](https://github.com/sandboxie-plus/Sandboxie/issues/445)
- fixed main window restore state from tray [#288](https://github.com/sandboxie-plus/Sandboxie/issues/288)



## [0.6.5 / 5.47.0] - 2021-01-31

### Added
- added detection for Waterfox.exe, Palemoon.exe and Basilisk.exe Firefox forks as well as Brave.exe [#468](https://github.com/sandboxie-plus/Sandboxie/issues/468)
- added Bluetooth API support, IPC port can be opened with "OpenBluetooth=y" [#319](https://github.com/sandboxie-plus/Sandboxie/issues/319)
  - this should resolve issues with many Unity games hanging on startup for a long time
- added enhanced RPC/IPC interface tracing
- when DefaultBox is not found by the SandMan UI, it will be recreated
- "Disable Forced Programs" time is now saved and reloaded

### Changed
- reduced SandMan CPU usage
- Sandboxie.ini and Templates.ini can now be UTF-8 encoded [#461](https://github.com/sandboxie-plus/Sandboxie/issues/461) [#197](https://github.com/sandboxie-plus/Sandboxie/issues/197)
  - this feature is experimental, files without a UTF-8 Signature should be recognised as well
  - "ByteOrderMark=yes" is obsolete, Sandboxie.ini now always comes with a BOM/Signature
- legacy language files can now be UTF-8 encoded
- reworked file migration behaviour, removed hardcoded lists in favour of templates [#441](https://github.com/sandboxie-plus/Sandboxie/issues/441)
  - you can now use "CopyAlways=", "DontCopy=" and "CopyEmpty=" that support the same syntax as "OpenFilePath="
  - "CopyBlockDenyWrite=program.exe,y" makes a write open call to a file that won't be copied fail instead of turning it read-only
- removed hardcoded SkipHook list in favour of templates

### Fixed
- fixed old memory pool leak in the Sbie driver [#444](https://github.com/sandboxie-plus/Sandboxie/issues/444)
- fixed issue with item selection in the access restrictions UI
- fixed updater crash in SbieCtrl.exe [#450](https://github.com/sandboxie-plus/Sandboxie/issues/450)
- fixed issues with RPC calls introduced in Sbie 5.33.1
- fixed recently broken 'terminate all' command
- fixed a couple minor UI issues with SandMan UI
- fixed IPC issue with Windows 7 and 8 resulting in process termination
- fixed "recover to" functionality



## [0.6.0 / 5.46.5] - 2021-01-25

### Added
- added confirmation prompts to terminate all commands
- added window title to boxed process info [#360](https://github.com/sandboxie-plus/Sandboxie/issues/360)
- added WinSpy based sandboxed window finder [#351](https://github.com/sandboxie-plus/Sandboxie/issues/351)
- added option to view disabled boxes and double-click on box to enable it

### Changed
- "Reset Columns" now resizes them to fit the content, and it can now be localised [#426](https://github.com/sandboxie-plus/Sandboxie/issues/426)
- modal windows are now centered to the parent [#417](https://github.com/sandboxie-plus/Sandboxie/issues/417)
- improved new box window [#417](https://github.com/sandboxie-plus/Sandboxie/issues/417)

### Fixed
- fixed issues with window modality [#409](https://github.com/sandboxie-plus/Sandboxie/issues/409)
- fixed issues when main window was set to be always on top [#417](https://github.com/sandboxie-plus/Sandboxie/issues/417)
- fixed a driver issue with Windows 10 Insider build 21286
- fixed issues with snapshot dialog [#416](https://github.com/sandboxie-plus/Sandboxie/issues/416)
- fixed an issue when writing to a path that already exists in the snapshot but not outside [#415](https://github.com/sandboxie-plus/Sandboxie/issues/415)



## [0.5.5 / 5.46.4] - 2021-01-17

### Added
- added "SandboxService=..." to force selected services to be started in the sandbox
- added template clean-up functionality to Plus UI
- added internet prompt to now also allow internet access permanently
- added browse button for box root folder in the SandMan UI [#382](https://github.com/sandboxie-plus/Sandboxie/issues/382)
- added Windows Explorer info message
- added option to keep the SandMan UI always on top [#352](https://github.com/sandboxie-plus/Sandboxie/issues/352)
- allow drag and drop file onto SandMan.exe to run it sandboxed [#355](https://github.com/sandboxie-plus/Sandboxie/issues/355)
- added start SandMan UI when a sandboxed application starts [#367](https://github.com/sandboxie-plus/Sandboxie/issues/367)
- recovery window can now list all files
- added file counter to recovery window
- when "NoAddProcessToJob=y" is specified, Chrome and related browsers now can fully use the job system
  - Note: "NoAddProcessToJob=y" reduces the box isolation, but the affected functions are mostly covered by UIPI anyway
- added optimized default column widths to Sbie view
- added template support for Yandex and Ungoogled Chromium browsers (by isaak654)

### Changed
- updated templates with multiple browsers fixes (thanks isaak654)
- when trying to take a snapshot of an empty sandbox a proper error message is displayed [#381](https://github.com/sandboxie-plus/Sandboxie/issues/381)
- new layout for the recovery window
- Sbie view sorting is now case insensitive

### Fixed
- fixed issue child window closing terminating application when main was hidden [#349](https://github.com/sandboxie-plus/Sandboxie/issues/349)
- fixed issues with non-modal windows [#349](https://github.com/sandboxie-plus/Sandboxie/issues/349)
- fixed issues connecting to driver in portable mode
- fixed minor issues with snapshot window
- fixed missing error message when attempting to create an already existing sandbox [#359](https://github.com/sandboxie-plus/Sandboxie/issues/359)
- fixed issue allowing to save setting when a sandbox was already deleted [#359](https://github.com/sandboxie-plus/Sandboxie/issues/359)
- fixed issues with disabled items in dark mode [#359](https://github.com/sandboxie-plus/Sandboxie/issues/359)
- fixed some dialogs not closing when pressing Esc [#359](https://github.com/sandboxie-plus/Sandboxie/issues/359)
- fixed tab stops on many windows



## [0.5.4d / 5.46.3] - 2021-01-11

### Changed
- improved access tracing, removed redundant entries
- OpenIpcPath=\BaseNamedObjects\[CoreUI]-* is now hardcoded in the driver no need for the template entry
- WindowsFontCache is now open by default
- refactored some IPC code in the driver

### Fixed
- FIXED SECURITY ISSUE ID-10: the registry isolation could be bypassed, present since Windows 10 Creators Update
- fixed creation time not always being properly updated in the SandMan UI



## [0.5.4c / 5.46.2] - 2021-01-10

### Added
- added "CallTrace=*" to log all system calls to the access log

### Changed
- improved IPC logging code
- improved MSG_2101 logging

### Fixed
- fixed more issues with IPC tracing
- fixed SBIE2101 issue with Chrome and derivatives



## [0.5.4b / 5.46.1] - 2021-01-08

### Added
- added "RunServiceAsSystem=..." allows specific named services to be run as system

### Changed
- refactored some code around SCM access

### Fixed
- fixed a crash issue in SbieSvc introduced with the last build
- fixed issue with SandMan UI update check
- FIXED SECURITY ISSUE ID-9: a Sandboxed process could start sandboxed as system even with DropAdminRights in place

### Removed
- removed "ProtectRpcSs=y" due to incompatibility with new isolation defaults



## [0.5.4 / 5.46.0] - 2021-01-06

### Added
- FIXED SECURITY ISSUE ID-4: Sandboxie now strips particularly problematic privileges from sandboxed system tokens
  - with those a process could attempt to bypass the sandbox isolation (thanks Diversenok)
  - old legacy behaviour can be enabled with "StripSystemPrivileges=n" (absolutely NOT Recommended)
- added new isolation options "ClosePrintSpooler=y" and "OpenSmartCard=n"
  - those resources are open by default, but for a hardened box it is desired to close them
- FIXED SECURITY ISSUE ID-5: added print spooler filter to prevent printers from being set up outside the sandbox
  - the filter can be disabled with "OpenPrintSpooler=y"
- added overwrite prompt when recovering an already existing file
- added "StartProgram=", "StartService=" and "AutoExec=" options to the SandMan UI
- added more compatibility templates (thanks isaak654) [#294](https://github.com/sandboxie-plus/Sandboxie/pull/294)

### Changed
- changed Emulated SCM behaviour, boxed services are no longer by default started as boxed system
  - use "RunServicesAsSystem=y" to enable the old legacy behaviour
  - Note: sandboxed services with a system token are still sandboxed and restricted
  - however not granting them a system token in the first place removes possible exploit vectors
  - Note: this option is not compatible with "ProtectRpcSs=y" and takes precedence!
- reworked dynamic IPC port handling
- improved Resource Monitor status strings

### Fixed
- FIXED SECURITY ISSUE ID-6: processes could spawn processes outside the sandbox (thanks Diversenok)
- FIXED SECURITY ISSUE ID-7: bug in the dynamic IPC port handling allowed to bypass IPC isolation
- fixed issue with IPC tracing
- FIXED SECURITY ISSUE ID-8: CVE-2019-13502 "\RPC Control\LSARPC_ENDPOINT" is now filtered by the driver (thanks Diversenok)
  - this allowed some system options to be changed, to disable filtering use "OpenLsaEndpoint=y"
- fixed hooking issues SBIE2303 with Chrome, Edge and possibly others [#68](https://github.com/sandboxie-plus/Sandboxie/issues/68) [#166](https://github.com/sandboxie-plus/Sandboxie/issues/166)
- fixed failed check for running processes when performing snapshot operations
- fixed some box options checkboxes were not properly initialised
- fixed unavailable options are not properly disabled when SandMan is not connected to the driver
- fixed MSI installer not being able to create "C:\Config.msi" folder on Windows 20H2 [#219](https://github.com/sandboxie-plus/Sandboxie/issues/219)
- added missing localisation to generic list commands
- fixed issue with "iconcache_*" when running sandboxed Windows Explorer
- fixed more issues with groups



## [0.5.3b / 5.45.2] - 2021-01-02

### Added
- added settings for the portable boxed root folder option
- added process name to resource log
- added command line column to the process view in the SandMan UI

### Fixed
- fixed a few issues with group handling [#262](https://github.com/sandboxie-plus/Sandboxie/issues/262)
- fixed issue with GetRawInputDeviceInfo when running a 32-bit program on a 64-bit system
- fixed issue when pressing apply in the "Resource Access" tab; the last edited value was not always applied
- fixed issue merging entries in Resource Access Monitor



## [0.5.3a / 5.45.2] - 2020-12-29

### Added
- added prompt to choose if links in the SandMan UI should be opened in a sandboxed or unsandboxed browser [#273](https://github.com/sandboxie-plus/Sandboxie/issues/273)
- added more recovery options
- added "ClosedClsid=" to block COM objects from being used when they cause compatibility issues
- added "ClsidTrace=*" option to trace COM usage
- added "ClosedRT=" option to block access to problematic Windows RT interfaces
- added option to make a link for any selected process to SandMan UI
- added option to reset all hidden messages
- added more process presets "force program" and "allow internet access"
- added "SpecialImage=chrome,some_electron_app.exe" option to Sandboxie.ini, valid image types "chrome", "firefox"
  - with this option you can enable special hardcoded workarounds to new obscure forks of those browsers
- added German translation (thanks bastik-1001) to the SandMan UI
- added Russian translation (thanks lufog) to the SandMan UI
- added Portuguese translation (thanks JNylson ) to the SandMan UI

### Changed
- changed docs and update URLs to the new sandboxie-plus.com domain
- greatly improved the setup script (thanks mpheath)
- "OpenClsid=" and "ClosedClsid=" now support specifying a program or group name
- by default, when started in portable mode, the sandbox folder will be located in the parent directory of the Sandboxie instance

### Fixed
- grouping menu not fully working in the new SandMan UI [#277](https://github.com/sandboxie-plus/Sandboxie/issues/277)
- fixed not being able to set quick recovery in SandMan UI
- fixed resource leak when loading process icons in SandMan UI
- fixed issue with OpenToken debug options
- fixed Chrome crashing on websites that cause the invocation of "FindAppUriHandlersAsync" [#198](https://github.com/sandboxie-plus/Sandboxie/issues/198)
- fixed issue connecting to the driver when starting in portable mode
- fixed missing template setup when creating new boxes

### removed
- removed obsolete "OpenDefaultClsid=n" use "ClosedClsid=" with the appropriate values instead
- removed suspend/resume menu entry, pooling that state wastes substantial CPU cycles; use TaskExplorer for that functionality



## [0.5.2a / 5.45.1] - 2020-12-23

### Fixed
- fixed translation support in the SandMan UI
- fixed sandboxed Windows Explorer issue [#289](https://github.com/sandboxie-plus/Sandboxie/issues/289)
- fixed simplified Chinese localisation



## [0.5.2 / 5.45.1] - 2020-12-23

### Added
- added advanced new box creation dialog to SandMan UI
- added show/hide tray context menu entry
- added refresh button to file recovery dialog
- added mechanism to load icons from {install-dir}/Icons/{icon}.png for UI customisation
- added tray indicator to show disabled forced program status in the SandMan UI
- added program name suggestions to box options in SandMan UI
- added saving of column sizes in the options window

### Changed
- reorganised the advanced box options
- changed icons (thanks Valinwolf for picking the new ones) [#235](https://github.com/sandboxie-plus/Sandboxie/issues/235)
- updated Templates.ini (thanks isaak654) [#256](https://github.com/sandboxie-plus/Sandboxie/pull/256) [#258](https://github.com/sandboxie-plus/Sandboxie/pull/258)
- increased max value for disable forced process time in SandMan UI

### Fixed
- fixed BSoD introduced in 5.45.0 when using Windows 10 "core isolation" [#221](https://github.com/sandboxie-plus/Sandboxie/issues/221)
- fixed minor issue with lingering/leader processes
- fixed menu issue in SandMan UI
- fixed issue with stop behaviour page in SandMan UI
- fixed issue with Plus installer not displaying KmdUtil window
- fixed SandMan UI saving UI settings on Windows shutdown
- fixed issue with Plus installer autorun [#247](https://github.com/sandboxie-plus/Sandboxie/issues/247)
- fixed issue with legacy installer not removing all files
- fixed a driver compatibility issue with Windows 20H1 and later [#228](https://github.com/sandboxie-plus/Sandboxie/issues/228)
  - this solves "stop pending", LINE messenger hanging and other issues
- fixed quick recovery issue in SbieCtrl.exe introduced in 5.45.0 [#224](https://github.com/sandboxie-plus/Sandboxie/issues/224)
- fixed issue advanced hide process settings not saving
- fixed some typos in the UI (thanks isaak654) [#252](https://github.com/sandboxie-plus/Sandboxie/pull/252) [#253](https://github.com/sandboxie-plus/Sandboxie/pull/253) [#254](https://github.com/sandboxie-plus/Sandboxie/pull/254)
- fixed issue with GetRawInputDeviceInfo failing when boxed processes are put in a job object [#176](https://github.com/sandboxie-plus/Sandboxie/issues/176) [#233](https://github.com/sandboxie-plus/Sandboxie/issues/233)
  - this fix resolves issues with CP2077 and other games not getting keyboard input (thanks Rostok)
- fixed failing ClipCursor won't longer span the message log
- fixed issue with adding recovery folders in SandMan UI
- fixed issue with Office 2019 template when using a non-default Sbie install location
- fixed issue setting last access attribute on sandboxed folders [#218](https://github.com/sandboxie-plus/Sandboxie/issues/218)
- fixed issue with process start signal



## [0.5.1 / 5.45.0] - 2020-12-12

### Added
- added simple view mode

### Changed
- updated SandMan UI to use Qt 5.15.1

### Fixed
- fixed crash issue with progress dialog
- fixed progress dialog cancel button not working for update checker
- fixed issue around NtQueryDirectoryFile when deleting sandbox content
- fixed dark theme in the notification window
- fixed issue with disable force programs tray menu



## [0.5.0 / 5.45.0] - 2020-12-06

### Added
- added new notification window
- added user interactive control mechanism when using the new SandMan UI
  - when a file exceeds the copy limit instead of failing, the user is prompted if the file should be copied or not
  - when internet access is blocked it now can be exempted in real time by the user
- added missing file recovery and auto/quick recovery functionality [#188](https://github.com/sandboxie-plus/Sandboxie/issues/188) [#178](https://github.com/sandboxie-plus/Sandboxie/issues/178)
- added silent MSG_1399 boxed process start notification to keep track of short lived boxed processes
- added ability to prevent system wide process starts, Sandboxie can now instead of just alerting also block processed on the alert list
  - set "StartRunAlertDenied=y" to enable process blocking
- the process start alert/block mechanism can now also handle folders use "AlertFolder=..."
- added ability to merge snapshots [#151](https://github.com/sandboxie-plus/Sandboxie/issues/151)
- added icons to the sandbox context menu in the new UI
- added more advanced options to the sandbox options window
- added file migration progress indicator
- added more run commands and custom run commands per sandbox
  - users can now specify programs to be available from the Run Menu of the sandbox
  - also processes can be pinned to that list from the presets menu
- added more Windows 10 specific template presets
- added ability to create desktop shortcuts to sandboxed items
- added icons to box option tabs
- added box grouping
- added new debug option "DebugTrace=y" to log debug output to the trace log
- added check for updates to the new SandMan UI
- added check for updates to the legacy SbieCtrl UI

### Changed
- file migration limit can now be disabled by specifying "CopyLimitKb=-1" [#526](https://github.com/sandboxie-plus/Sandboxie/issues/526)
- improved and refactored message logging mechanism, reducing memory usage by factor of 2
- terminated boxed processes are now kept listed for a couple of seconds
- reworked sandbox deletion mechanism of the new UI
- restructured sandbox options window
- SbieDll.dll can now be compiled with an up to date ntdll.lib (Thanks to TechLord from Team-IRA for help)
- improved automated driver self repair

### Fixed
- fixed issues migrating files > 4GB
- fixed an issue that would allow a malicious application to bypass the internet blockade
- fixed issue when logging messages from a non-sandboxed process, added process_id parameter to API_LOG_MESSAGE_ARGS
- fixed issues with localisation
- fixed issue using file recovery in legacy UI SbieCtrl.exe when "SeparateUserFolders=n" is set
- when a program is blocked from starting due to restrictions no redundant messages are issued any more
- fixed UI not properly displaying async errors
- fixed issues when a snapshot operation failed
- fixed some special cases of IpcPath and WinClass in the new UI
- fixed driver issues with WHQL passing compatibility testing
- fixed issues with Classic installer



## [0.4.5 / 5.44.1] - 2020-11-16

### Added
- added "Terminate all processes" and "disable forced programs" commands to tray menu in SandMan UI
- program start restrictions settings now can be switched between a whitelist and a blacklist
  - programs can be terminated and blacklisted from the context menu
- added additional process context menu options, lingering and leader process can be now set from menu
- added option to view template presets for any given box
- added text filter to templates view
- added new compatibility templates:
  - Windows 10 core UI component: OpenIpcPath=\BaseNamedObjects\[CoreUI]-* solving issues with Chinese Input and Emojis [#120](https://github.com/sandboxie-plus/Sandboxie/issues/120) [#88](https://github.com/sandboxie-plus/Sandboxie/issues/88)
  - Firefox Quantum, access to Windows's FontCachePort for compatibility with Windows 7
- added debug option "OriginalToken=y" which allows sandboxed processes to retain their original unrestricted token [EXPERIMENTAL]
  - this option is comparable with "OpenToken=y" and is intended only for testing and debugging, as it breaks most security measures (!)
- added debug option "NoSandboxieDesktop=y" it disables the desktop proxy mechanism
  - Note: without an unrestricted token with this option applications won't be able to start
- added debug option "NoSysCallHooks=y" it disables the sys call processing by the driver
  - Note: without an unrestricted token with this option applications won't be able to start
- added ability to record verbose access traces to the Resource Monitor
  - use INI options "FileTrace=*", "PipeTrace=*", "KeyTrace=*", "IpcTrace=*", "GuiTrace=*" to record all events
  - replace "*" to log only: "A" - allowed, "D" - denied, or "I" - ignore events
- added ability to record debug output strings to the Resource Monitor
  - use INI option DebugTrace=y to enable

### Changed
- AppUserModelID string no longer contains Sandboxie version string
- now by default Sbie's application manifest hack is disabled, as it causes problems with version checking on Windows 10
  - to enable old behaviour add "PreferExternalManifest=y" to the global or the box specific INI section
- the resource log mechanism can now handle multiple strings to reduce on string copy operations

### Fixed
- fixed issue with disabling some restriction settings failed
- fixed disabling of internet block from the presets menu sometimes failed
- the software compatibility list in the SandMan UI now shows the proper template names
- fixed use of freed memory in the driver
- replaced swprintf with snwprintf to prevent potential buffer overflow in SbieDll.dll
- fixed bad list performance with resource log and API log in SandMan UI



## [0.4.4 / 5.44.0] - 2020-11-03

### Added
- added SbieLdr [EXPERIMENTAL]

### Changed
- moved code injection mechanism from SbieSvc to SbieDll
- moved function hooking mechanism from SbieDrv to SbieDll
- introduced a new driverless method to resolve WoW64 ntdll base address

### Removed
- removed support for Windows Vista x64



## [0.4.3 / 5.43.7] - 2020-11-03

### Added
- added disable forced programs menu command to the SandMan UI

### Fixed
- fixed file rename bug introduced with an earlier Driver Verifier fix [#174](https://github.com/sandboxie-plus/Sandboxie/issues/174) [#153](https://github.com/sandboxie-plus/Sandboxie/issues/153)
- fixed issue saving access lists
- fixed issue with program groups parsing in the SandMan UI
- fixed issue with internet access restriction options [#177](https://github.com/sandboxie-plus/Sandboxie/issues/177) [#185](https://github.com/sandboxie-plus/Sandboxie/issues/185)
- fixed issue deleting sandbox when located on a drive directly [#139](https://github.com/sandboxie-plus/Sandboxie/issues/139)



## [0.4.2 / 5.43.6] - 2020-10-10

### Added
- added "explore box" content menu option

### Fixed
- fixed thread handle leak in SbieSvc and other components [#144](https://github.com/sandboxie-plus/Sandboxie/issues/144)
- msedge.exe is now categorized as a Chromium derivate
- fixed Chrome 86+ compatibility bug with Chrome's own sandbox [#149](https://github.com/sandboxie-plus/Sandboxie/issues/149)



## [0.4.1 / 5.43.5] - 2020-09-12

### Added
- added core version compatibility check to SandMan UI
- added shell integration options to SbiePlus

### Changed
- SbieCtrl no longer auto-shows the tutorial on first start
- when hooking to the trampoline, the migrated section of the original function is no longer noped out due to causing issues with Unity games

### Fixed
- fixed colour issue with vertical tabs in dark mode
- fixed wrong path separators when adding new forced folders
- fixed directory listing bug introduced in 5.43
- fixed issues with settings window when not being connected to driver
- fixed issue when starting SandMan UI as admin
- fixed auto-content-delete not working with SandMan UI



## [0.4.0 / 5.43] - 2020-09-05

### Added
- added a proper custom installer to the Plus release
- added sandbox snapshot functionality to Sbie core
  - filesystem is saved incrementally, the snapshots built upon each other
  - each snapshot gets a full copy of the box registry for now
  - each snapshot can have multiple children snapshots
- added access status to Resource Monitor
- added setting to change border width [#113](https://github.com/sandboxie-plus/Sandboxie/issues/113)
- added snapshot manager UI to SandMan
- added template to enable authentication with an Yubikey or comparable 2FA device
- added UI for program alert
- added software compatibility options to the UI

### Changed
- SandMan UI now handles deletion of sandbox content on its own
- no longer adding redundant resource accesses as new events

### Fixed
- fixed issues when hooking functions from delay loaded libraries
- fixed issues when hooking an already hooked function
- fixed issues with the new box settings editor

### Removed
- removed deprecated workaround in the hooking mechanism for an obsolete anti-malware product



## [0.3.5 / 5.42.1] - 2020-07-19

### Added
- added settings window
- added translation support
- added dark theme
- added auto start option
- added sandbox options
- added debug option "NoAddProcessToJob=y"

### Changed
- improved empty sandbox tray icon
- improved message parsing
- updated homepage links

### Fixed
- fixed INI issue with SandMan.exe when renaming sandboxes
- fixed INI auto reload bug introduced in the last build
- fixed issue when hooking delayed loaded libraries



## [0.3 / 5.42] - 2020-07-04

### Added
- API_QUERY_PROCESS_INFO can be now used to get the original process token of sandboxed processes
  - Note: this capability is used by TaskExplorer to allow inspecting sandbox internal tokens
- added option "KeepTokenIntegrity=y" to make the Sbie token keep its initial integrity level (debug option)
  - Note: do not use Debug Options if you don't know their security implications (!)
- added process id to log messages very useful for debugging
- added finder to resource log
- added option "HideHostProcess=program.exe" to hide unsandboxed host processes
  - Note: Sbie hides by default processes from other boxes, this behaviour can now be controlled with "HideOtherBoxes=n"
- sandboxed RpcSs and DcomLaunch can now be run as system with the option "ProtectRpcSs=y" however this breaks the sandboxed Windows Explorer and others
- built-in Clsid whitelist can now be disabled with "OpenDefaultClsid=n"
- processes can be now terminated with the del key, and require a confirmation
- added sandboxed window border display to SandMan.exe
- added notification for Sbie log messages
- added Sandbox Presets submenu to quickly change some settings
  - Enable/Disable API logging; LogAPI DLLs are now distributed with Sandboxie Plus
  - Drop admin rights
  - Block/Allow internet access
  - Block/Allow access to files on the network
- added more info to the sandbox status column
- added path column to SbieModel
- added info tooltips in SbieView

### Changed
- reworked ApiLog, added PID and PID filter
- auto config reload on change is now delayed by 500ms to prevent reloading multiple times on incremental changes
- Sandbox names now replace "_" with " " thus enabling names that consist of separate words

### Fixed
- added missing PreferExternalManifest initialisation to portable mode
- FIXED SECURITY ISSUE ID-2: fixed permission issues with sandboxed system processes
  - Note: you can use "ExposeBoxedSystem=y" for the old behaviour (debug option)
- FIXED SECURITY ISSUE ID-3: fixed missing SCM access check for sandboxed services (thanks Diversenok)
  - Note: to disable the access check use "UnrestrictedSCM=y" (debug option)
- fixed missing initialisation in service server that caused sandboxed programs to crash when querying service status
- fixed many bugs that caused the SbieDrv.sys to BSoD when running with Driver Verifier enabled [#57](https://github.com/sandboxie-plus/Sandboxie/issues/57)
  - 0xF6 in GetThreadTokenOwnerPid and File_Api_Rename
  - missing non-optional parameter for FltGetFileNameInformation in File_PreOperation
  - 0xE3 in Key_StoreValue and Key_PreDataInject



## [0.2.2 / 5.41.2] - 2020-06-19

### Added
- added option "SeparateUserFolders=n" to no longer have the user profile files stored separately in the sandbox
- added "SandboxieLogon=y" - it makes processes run under the SID of the "Sandboxie" user instead of the Anonymous user
  - Note: the global option "AllowSandboxieLogon=y" must be enabled, the "Sandboxie" user account must be manually created first and the driver reloaded, else process start will fail
- improved debugging around process creation errors in the driver

### Fixed
- fixed log messages getting lost after driver reload
- fixed MSI installer issue, see Proc_CreateProcessInternalW_RS5



## [0.2.1 / 5.41.1] - 2020-06-18

### Added
- added different sandbox icons for different types
  - Red LogAPI/BSA enabled
  - more to come :D
- added progress window for async operations that take time
- added DPI awareness [#56](https://github.com/sandboxie-plus/Sandboxie/issues/56)
- the driver file is now obfuscated to avoid false positives
- additional debug option for Sandboxie.ini named OpenToken=y which combines UnrestrictedToken=y and UnfilteredToken=y
  - Note: using these options weakens the sandboxing, they are intended for debugging and may be used for better application virtualization later

### Changed
- SbieDll.dll when processing InjectDll now looks in the SbieHome folder for the DLLs if the entered path starts with a backslash
  - i.e. "InjectDll=\LogAPI\i386\logapi32v.dll" or "InjectDll64=\LogAPI\amd64\logapi64v.dll"

### Fixed
- IniWatcher did not work in portable mode
- service path fix broke other services
- workaround for the MSI installer issue



## [0.2 / 5.41.0] - 2020-06-08

### Added
- IniWatcher, the .ini is now reloaded automatically every time it changes
- added Maintenance menu to the Sandbox menu, allowing to install/uninstall and start/stop Sandboxie driver, service
- SandMan.exe now is packed with Sbie files and when no Sbie is installed acts as a portable installation
- added option to clean-up logs

### Changed
- Sbie driver now first checks the home path for the configuration file Sandboxie.ini before checking SystemRoot

### Fixed
- FIXED SECURITY ISSUE ID-1: sandboxed processes could obtain a write handle on non-sandboxed processes (thanks Diversenok)
  - this allowed to inject code in non-sandboxed processes
- fixed issue boxed services not starting when the path contained a space
- NtQueryInformationProcess now returns the proper sandboxed path for sandboxed processes



## [0.1 / 5.40.2] - 2020-06-01

### Added
- created a new Qt-based UI named SandMan (Sandboxie Manager)
- Resource Monitor now shows the PID
- added basic API call log using updated BSA LogAPI library

### Changed
- reworked Resource Monitor to work with multiple event consumers
- reworked log to work with multiple event consumers



## [5.40.1] - 2020-04-10

### Added
- added the new "Other" type for the Resource Access Monitor
- added call to StartService to the logged Resources

### Fixed
- fixed "Windows Installer Service could not be accessed" that got introduced with Windows 1903
