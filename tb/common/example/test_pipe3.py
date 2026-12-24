import os
import cocotb
from cocotb.clock import Clock
from cocotb.triggers import RisingEdge, ClockCycles
from valid_ready import Driver, Monitor, check, load_csv, drain
# Fail (instead of hanging) if this test runs longer than 1 ms of simulated time.
@cocotb.test(timeout_time=1, timeout_unit="ms")
async def pipe3_random_stalls(dut):
    cocotb.start_soon(Clock(dut.clk, 10, unit="ns").start())
    drv = Driver(dut.clk, dut.in_valid, dut.in_data, dut.in_ready)
    mon = Monitor(dut.clk,dut.out_valid,dut.out_data,dut.out_ready) 
    dut.rst.value = 1
    await ClockCycles(dut.clk, 3)
    dut.rst.value = 0
    await RisingEdge(dut.clk)
    # Internal signals (not ports) can be read too: Vivek's persp_divide test reads inv_w / x_ndc / y_ndc the same way.
    assert int(dut.v3.value) == 0, f"after reset, internal v3 should be 0, got {dut.v3.value}"

    path = os.path.join(os.path.dirname(__file__), "pipe3_vectors.csv")
    rows = load_csv(path)
    inputs   = [r["in"] for r in rows]
    expected = [r["out"] for r in rows] 

    cocotb.start_soon(mon.run())  
    await drv.send(inputs)           

    await drain(dut.clk, mon, len(expected), max_cycles=1000)

    check(expected, mon.received)

