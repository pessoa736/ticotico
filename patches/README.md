# Patches
## Gravity
### gravity-patch.patch
- `gravity_parser.c`, `gravity_vm.c` : Remove ENV and FILE optional libraries.
- `gravity_config.h` : Force define `bzero` if it doesn't exist.
- `gravity_opt_json.c`, `gravity_vm.c`, `gravity_json.c` : Rename `json_parse` to prevent a conflict.
## naett
### naett-android-method.patch
- `naett.c`, on Android only : Say the method and the time limit before the connection is made. After it, a PUT and a DELETE went out as a POST.
### naett-linux-exit.patch
- `naett.c`, on Linux only : Stop the thread of the requests before the program ends. With one on its way, the program crashed at exit.
