# Lua 5.5.1

`src/*.c` and `src/*.h` of <https://www.lua.org/ftp/lua-5.5.1.tar.gz>,
unmodified. SHA-256 of the archive, as lua.org publishes it:
`1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce`.

`src/runner/runner.mk` builds the library from these, leaving out the programs
`lua.c` and `luac.c`. MIT licence; the notice is at the end of `lua.h`.
