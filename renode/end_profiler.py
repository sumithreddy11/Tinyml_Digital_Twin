cpu = self.Machine['sysbus.cpu']
bus = self.Machine.SystemBus

completed = bus.ReadDoubleWord(0x20000008)

if completed == 1:

    end_cycles = cpu.ElapsedCycles

    f = open("C:\\TinyML_DigitalTwin\\renode\\start_cycles.txt", "r")
    start_cycles = int(f.read())
    f.close()

    workload_cycles = end_cycles - start_cycles

    print("========================================")
    print("   TinyML Digital Twin Profiler")
    print("========================================")
    print("START cycles    :", start_cycles)
    print("END cycles      :", end_cycles)
    print("WORKLOAD cycles :", workload_cycles)
    print("COMPLETED       : YES")
    print("========================================")

else:

    print("Workload has not completed yet.")