#!/bin/bash
# Run cppcheck + MISRA add-on on the project's own modules.
cppcheck --addon=$HOME/cppcheck-src/addons/misra.py \
  --enable=warning,style,performance,portability,information \
  --std=c11 --inline-suppr \
  -D __GNUC__ -D STM32F407xx -D USE_HAL_DRIVER -D DEBUG \
  -I Core/Inc -I Drivers/STM32F4xx_HAL_Driver/Inc \
  -I Drivers/CMSIS/Device/ST/STM32F4xx/Include -I Drivers/CMSIS/Include \
  --suppress=missingIncludeSystem "--suppress=*:Drivers/*" \
  Core/Src/park_logic.c Core/Src/scheduler.c Core/Src/timing.c \
  Core/Src/leds.c Core/Src/status.c Core/Src/hcsr04_sensor.c Core/Src/main.c \
  2> cppcheck_report.txt

echo "Findings per rule:"
grep -o "misra-c2012-[0-9.]*" cppcheck_report.txt | sort | uniq -c