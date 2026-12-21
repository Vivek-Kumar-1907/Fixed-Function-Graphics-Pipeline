import os
import cocotb
from cocotb.clock import Clock
from cocotb.triggers import RisingEdge, ClockCycles
from valid_ready import Driver, Monitor, check, load_csv

@cocotb.test()
async def pipe3_random_stalls(dut):
    cocotb.start_soon(Clock(dut.clk, 10, unit="ns").start())
    drv = Driver(dut.clk, dut.in_valid, dut.in_data, dut.in_ready)
    mon = Monitor(dut.clk,dut.out_valid,dut.out_data,dut.out_ready) 
    dut.rst.value = 1
    await ClockCycles(dut.clk, 3)
    dut.rst.value = 0

    path = os.path.join(os.path.dirname(__file__), "pipe3_vectors.csv")
    rows = load_csv(path)
    inputs   = [r["in"] for r in rows]
    expected = [r["out"] for r in rows] 

    cocotb.start_soon(mon.run())  
    await drv.send(inputs)           

    for _ in range(1000):   
        if len(mon.received) >= len(expected):
            break
        await RisingEdge(dut.clk)

    check(expected, mon.received)