cpu = self.Machine['sysbus.cpu']
bus = self.Machine.SystemBus

print("========================================")
print("   TinyML Digital Twin Profiler")
print("========================================")

ready = bus.ReadDoubleWord(0x20000000)
completed = bus.ReadDoubleWord(0x20000008)

print("Initial READY     :", ready)
print("Initial COMPLETED :", completed)

if ready == 1 and completed == 0:

    start_cycles = cpu.ElapsedCycles

    print("START cycles      :", start_cycles)

    # Store START value for the END profiler
    f = open("C:\\TinyML_DigitalTwin\\renode\\start_cycles.txt", "w")
    f.write(str(start_cycles))
    f.close()

    bus.WriteDoubleWord(0x20000000, 0)

    print("Workload released.")

else:

    print("ERROR: Firmware is not at workload gate.")

print("========================================")