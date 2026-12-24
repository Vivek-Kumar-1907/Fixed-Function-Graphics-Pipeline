import cocotb
from cocotb.triggers import Timer
COLOURS = [
    (255, 255, 255),  # 0 white
    (255, 255,   0),  # 1 yellow
    (  0, 255, 255),  # 2 cyan
    (  0, 255,   0),  # 3 green
    (255,   0, 255),  # 4 magenta
    (255,   0,   0),  # 5 red
    (  0,   0, 255),  # 6 blue
    (  0,   0,   0),  # 7 black
]

@cocotb.test()
async def bars_test(dut):
    dut.vde.value = 1

    for n in range(8):
        for h in (80*n,80*n+79):   
            dut.h_count.value=h
            await Timer(1,unit="ns")
            got = (int(dut.red.value), int(dut.green.value), int(dut.blue.value))
            assert got==COLOURS[n], f"h={h} bar {n}: expected {COLOURS[n]}, got {got}"
    dut.vde.value=0
    dut.h_count.value=100
    await Timer(1, unit="ns")
    got = (int(dut.red.value), int(dut.green.value), int(dut.blue.value))
    assert got==(0,0,0),f"the colors dont match when vde==0 , its supposed to be 0,0,0 but its {got}"
