set(CMAKE_HOST_SYSTEM "Linux-6.18.33.2-microsoft-standard-WSL2")
set(CMAKE_HOST_SYSTEM_NAME "Linux")
set(CMAKE_HOST_SYSTEM_VERSION "6.18.33.2-microsoft-standard-WSL2")
set(CMAKE_HOST_SYSTEM_PROCESSOR "x86_64")

include("/work/projects/switch-pinyon-host/cmake/aarch64-none-elf-gcc.cmake")

set(CMAKE_SYSTEM "Switch-1")
set(CMAKE_SYSTEM_NAME "Switch")
set(CMAKE_SYSTEM_VERSION "1")
set(CMAKE_SYSTEM_PROCESSOR "aarch64")

set(CMAKE_CROSSCOMPILING "TRUE")

set(CMAKE_SYSTEM_LOADED 1)
