TARGET = stm32f446re_test

CC = arm-none-eabi-gcc
OBJCOPY = arm-none-eabi-objcopy
SIZE = arm-none-eabi-size

CFLAGS = -mcpu=cortex-m4 -mthumb -mfloat-abi=soft \
         -ffreestanding -fdata-sections -ffunction-sections \
         -Wall -Wextra -O0

LDFLAGS = -T linker.ld \
          -nostartfiles \
          -Wl,--gc-sections \
          -Wl,-Map=$(TARGET).map

C_SOURCES = main.c
ASM_SOURCES = startup.s

all: $(TARGET).elf $(TARGET).bin
	$(SIZE) $(TARGET).elf

$(TARGET).elf: $(C_SOURCES) $(ASM_SOURCES) linker.ld
	$(CC) $(CFLAGS) $(LDFLAGS) $(ASM_SOURCES) $(C_SOURCES) -o $@

$(TARGET).bin: $(TARGET).elf
	$(OBJCOPY) -O binary $< $@

clean:
	del /Q $(TARGET).elf $(TARGET).bin $(TARGET).map 2>nul || exit 0