# A game for Nintendo Switch homebrew.
#   make -j4 dist        NAME.nro and dist/NAME-switch.zip, ready for the SD card
#   make -j4 linux       the same game for checks on this PC: build/pc/NAME shots <folder> | soak <seconds> <seed>   (make asan: with memory checks)
#   make send IP=x.x.x.x sends it to a console that waits in the homebrew menu (press Y there)
# ---- Change these five for every game. TITLE_ID: 05, ten hex digits of your own, 0000. Never change it after the first release, the console knows the game by it ----
NAME := my-game
TITLE := My Game
AUTHOR := My Name
VERSION := 0.1.0
TITLE_ID := 05AAAAAAAAAA0000

SRC := $(filter-out src/platform_%,$(wildcard src/*.cpp))
FLAGS := -std=gnu++20 -g -Isrc -Wall -Wextra -Wno-missing-field-initializers -Wno-misleading-indentation -DNAME='"$(NAME)"' -DTITLE='"$(TITLE)"' -DVERSION='"$(VERSION)"'
.PHONY: all dist linux asan send clean
all: $(NAME).nro

TOOLS := $(DEVKITPRO)/tools/bin
CXX_NX := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-g++
ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
WRAP := -Wl,--wrap=svcBreak -Wl,--wrap=nvGpuChannelKickoff
LIBS := -L$(DEVKITPRO)/portlibs/switch/lib -L$(DEVKITPRO)/libnx/lib -lEGL -lGLESv2 -lglapi -ldrm_nouveau -lz -lnx -lm
build/nx/%.o: src/%.cpp Makefile
	@test -n "$(DEVKITPRO)" || { echo "Set DEVKITPRO to the devkitPro folder"; exit 1; }
	@mkdir -p $(@D)
	$(CXX_NX) $(FLAGS) -O2 -ffunction-sections -fdata-sections -fno-rtti -fno-exceptions $(ARCH) -D__SWITCH__ -isystem $(DEVKITPRO)/libnx/include -isystem $(DEVKITPRO)/portlibs/switch/include -MMD -c $< -o $@
build/$(NAME).elf: $(SRC:src/%.cpp=build/nx/%.o) build/nx/platform_switch.o
	$(CXX_NX) -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,--gc-sections $(WRAP) $^ $(LIBS) -o $@
$(NAME).nro: build/$(NAME).elf icon.jpg $(shell find romfs -type f)
	$(TOOLS)/nacptool --create "$(TITLE)" "$(AUTHOR)" "$(VERSION)" build/$(NAME).nacp --titleid=$(TITLE_ID)
	$(TOOLS)/elf2nro $< $@ --icon=icon.jpg --nacp=build/$(NAME).nacp --romfsdir=romfs
dist: $(NAME).nro
	rm -rf build/sd dist/$(NAME)-switch.zip && mkdir -p build/sd/switch/$(NAME) dist
	cp $< build/sd/switch/$(NAME)/ && cd build/sd && zip -qr ../../dist/$(NAME)-switch.zip switch
send: $(NAME).nro
	$(TOOLS)/nxlink -a $(IP) -p $(NAME)/$(NAME).nro $<

build/pc/%.o: src/%.cpp Makefile
	@mkdir -p $(@D)
	$(CXX) $(FLAGS) -O2 -MMD -c $< -o $@
build/asan/%.o: src/%.cpp Makefile
	@mkdir -p $(@D)
	$(CXX) $(FLAGS) -O1 -fsanitize=address,undefined -MMD -c $< -o $@
linux: build/pc/$(NAME)
build/pc/$(NAME): $(SRC:src/%.cpp=build/pc/%.o) build/pc/platform_linux.o
	$(CXX) $^ -lEGL -lGLESv2 -lz -pthread -o $@
asan: build/asan/$(NAME)
build/asan/$(NAME): $(SRC:src/%.cpp=build/asan/%.o) build/asan/platform_linux.o
	$(CXX) -fsanitize=address,undefined $^ -lEGL -lGLESv2 -lz -pthread -o $@
clean:
	rm -rf build dist $(NAME).nro
-include $(wildcard build/*/*.d)
