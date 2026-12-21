import cocotb
from cocotb.clock import Clock 
from cocotb.triggers import RisingEdge,ClockCycles,ReadOnly 
@cocotb.test()
async def timing_test(dut):
    cocotb.start_soon(Clock(dut.clk, 40, unit="ns").start())
    dut.rst.value=1
    await ClockCycles(dut.clk,3)
    dut.rst.value=0
    await RisingEdge(dut.clk)
    await ReadOnly()
    prev_h=int(dut.h_count.value)
    prev_v=int(dut.v_count.value)
    # dut._log.info(f"h_count={h}")
    # dut._log.info(f"v_count={v}")
    # await ClockCycles(dut.clk,10)
    for _ in range(800):
        await RisingEdge(dut.clk)
        await ReadOnly()
        now_h=int(dut.h_count.value)
        now_v=int(dut.v_count.value)
        if prev_h==799:
            assert now_h==0,f"h after 799 was supposed to be 0 , but its {now_h}"
            assert now_v==(prev_v+1)%525,f"after one line v was supposed to inc but it didnt"
        else:
            assert now_h==prev_h+1,f"h after {prev_h} ,{prev_h+1} was expected but it became {now_h}"
            assert now_v==prev_v,f"v is supposed to stay same but its different {now_v}<--{prev_v}"
        prev_h,prev_v=now_h,now_v

@cocotb.test()
async def sync_test(dut):
    cocotb.start_soon(Clock(dut.clk, 40, unit="ns").start())
    dut.rst.value=1
    await ClockCycles(dut.clk,3)
    dut.rst.value=0
    while(dut.h_count.value!=0):
        await RisingEdge(dut.clk)
        await ReadOnly()
    low_count=0
    first_low=None
    for _ in range(800):
        if( int(dut.hsync.value)==0):
            low_count+=1
            if first_low is None: first_low=int(dut.h_count.value)
        await RisingEdge(dut.clk)
        await ReadOnly()
    assert low_count==96 ,f"the number of hsync low pulse were supposed to be 96 but its {low_count}"
    assert first_low==656 ,f"the hysnc low was supposed to be at h_count 656 , but its at {first_low}"

    