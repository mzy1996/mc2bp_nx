#---------------------------------------------------------------------------------
# Modern Combat 2: Black Pegasus -- Nintendo Switch wrapper (32-bit / AArch32,
# android32 / dcr32).
#
# Ships NO game code and NO game assets: the player's own APK supplies
# libsandstorm2.so and their own extracted data supplies the paks; both are
# read at run time. Build with ./build.sh (MSYS2 + devkitARM; see build.sh).
#---------------------------------------------------------------------------------
TARGET               := mc2bp_nx
PORT_NPDM_PROGRAM_ID := 0x01000000000010D2
PORT_NPDM_VERSION    := 0.0.37
# The engine's own stack use on the PS Vita port was 9 MB; here it runs on the
# main thread, whose stack the NPDM makes 10 MB.
PORT_NPDM_MAIN_STACK := 0xA00000

# The engine loads its paks with many small reads.
PORT_CFLAGS += -DRT_STDIO_READ_BUF=65536

include runtime/runtime.mk

# The ExeFS `main` is a 32-bit NSO. devkitPro's elf2nso takes AArch64 only
# (the upstream ports run a container build that carries a 32-bit one), so the
# port converts its own ELF32: three LZ4 segments, the format elf2nso.c writes.
$(BUILD)/$(TARGET).nso: $(TARGET).elf | $(BUILD)
	@echo $(TARGET).nso
	@python3 tools/elf2nso32.py $< $@
