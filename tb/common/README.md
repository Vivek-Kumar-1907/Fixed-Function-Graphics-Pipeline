# GPU-on-FPGA: RTL test setup (Verilator + cocotb)
## Folder layout (the parts this framework adds)
 
```
rtl/<block>/                 design code, one folder per block (team layout)
tb/
├── Makefile.common          shared settings (don't edit unless you know why)
├── common/
│   ├── valid_ready.py       Driver, Monitor, check(), load_csv()
│   ├── README.md            this file
│   └── example/             a complete worked example: pipe3 (+ pipe3_broken)  <- copy this one
├── hdmi/                    tests for rtl/hdmi (vga_timing, color_bars)
└── <block>/                 your block's Makefile + test_<block>.py
```
 
## One-time setup (Ubuntu)
 
1. **Verilator 5.036 or newer** 
   ```bash
   sudo apt install -y git help2man perl python3 make autoconf g++ flex bison ccache \
                       libfl2 libfl-dev zlib1g zlib1g-dev
   git clone https://github.com/verilator/verilator ~/tools/verilator
   cd ~/tools/verilator && git checkout stable
   autoconf && ./configure && make -j$(nproc) && sudo make install
   hash -r && verilator --version
   ```
   Run the whole `apt` line. If `help2man` or `libfl-dev` is missing, the build fails near the end.
 
2. **cocotb in a virtual environment:**
   ```bash
   python3 -m venv ~/venvs/cocotb
   source ~/venvs/cocotb/bin/activate
   pip install cocotb pytest
   cocotb-config --version          # tested with 2.1.0
   ```
   Then install the exact Python package versions we tested with:
   ```bash
   pip install -r tb/requirements.txt
   ```

**Tested with:**
- `Verilator 5.054 2026-11-01 rev v5.054-62-ge4c94116f`
- Python packages: see `tb/requirements.txt` (cocotb 2.1.0)
3. **In every new terminal**, activate the venv first: `source ~/venvs/cocotb/bin/activate`.
 
## Running a test
 
```bash
cd tb/common/example
make                    # build + run on Verilator; look for "FAIL=0"
make SIM=icarus         # same test on Icarus
make clean              # delete the compiled simulator (do this when switching TOP or SIM)
```
 
## Adding a test for your block
 
1. Your code lives in `rtl/<block>/`.
2. In `tb/<block>/`, create a `Makefile`:
   ```make
   TOP                 ?= <top module name, not file name>
   COCOTB_TOPLEVEL      = $(TOP)
   COCOTB_TEST_MODULES  = test_<block>                          # python file, no .py
   VERILOG_SOURCES     += $(PWD)/../../rtl/<block>/<file>.sv   # one line per .sv file needed
   include ../Makefile.common                                   # keep this as the LAST line
   ```
3. Write `tb/<block>/test_<block>.py`. Start from `tb/common/example/test_pipe3.py`.
 
## The toolkit (`tb/common/valid_ready.py`)
 
| Name | What it does |
|---|---|
| `Driver(clk, valid, data, ready, idle_prob=0.3)` | `await drv.send(list_of_values)` pushes values in over valid/ready, with random idle cycles. Holds each value until it's accepted. |
| `Monitor(clk, valid, data, ready, ready_prob=0.7)` | `cocotb.start_soon(mon.run())` drives a random `ready` on your output, records every accepted value in `mon.received`, and **asserts the hold rule** (no changing data or dropping valid while stalled). |
| `check(expected, actual)` | Compares two lists. Fails at the **first** difference with its index, then checks the lengths. |
| `load_csv(path)` | Reads a CSV with a header row into a list of dicts. Numbers become ints, anything else stays text. Use this for the golden-model dumps. |
 
### Typical test against the golden model
 
```python
path = os.path.join(os.path.dirname(__file__), "02_screen.csv")   # adjust to where the dumps live (dumps/ is not committed)
rows = load_csv(path)
expected = [r["inv_w"] for r in rows]
# ... Driver sends the inputs, Monitor collects outputs, then:
check(expected, mon.received)
```
 
Construct the `Driver` and `Monitor` **before** releasing reset, so `valid` and `ready` are 0 during reset.
Always drain with a limit (see `tb/common/example/test_pipe3.py`) so a design that loses items fails instead of hanging.
 
## Using the golden-model dumps
 
Checked against real dumps (`single/`, `offscreen/`, …): `load_csv()` reads `01_clip`, `02_screen`,
`03_tri` and `04_frag` correctly, including negative and very large values (Python ints have no size limit).
 
- **`counters.csv`** has text in its first column (`tris_in`, `dropped`, …), so `load_csv()` keeps
  non-numbers as strings. Turn it into a dict with `{r["name"]: r["value"] for r in rows}`.
- **Order matters, and the dumps use hardware order.** `check()` compares item by item. The team doc
  says `04_frag.csv` lists pixels in the order the hardware makes them (tile, then triangle, then row by
  row), and a pixel drawn twice appears twice. So compare in order. Don't sort.
- **Dropped/culled triangles** appear in `03_tri.csv` with all-zero values and a non-zero `status`.
  Filter with `if r["status"] == 0` when your block never outputs those.
- **Wide values:** plane values like `r_a0` need more than 32 bits (S20.32). Your RTL ports must be wide
  enough, and read them with `.to_signed()`.
- **Several input fields:** `Driver` drives ONE data signal. If your block takes x, y, z, w on one packed
  bus, pack them into one Python int first. If they're separate ports, the Driver needs a small extension.
  Ask Jnanesh.
- **`05_fb.hex`** is the exact framebuffer format (76,800 lines × 4 hex digits) that the HDMI side reads, so it
  can be loaded straight into the BRAM with `$readmemh` to show the golden image on the board.
 
## Gotchas (each of these cost us time)
 
- **`PluginImportFailure: pytest11`** crash at startup: fixed in `Makefile.common` with
  `export PYTEST_DISABLE_PLUGIN_AUTOLOAD = 1`. Don't remove it.
- **No trailing spaces in Makefiles.** Make treats them as part of the value (`verilog ` ≠ `verilog`).
- **Signed values:** cocotb reads signals as unsigned. For S16.16 and other signed formats, use
  `dut.sig.value.to_signed()`, otherwise −1 reads as 4294967295 and the compare fails.
- **`await ReadOnly()` before reading** after a clock edge; flops haven't updated right after `RisingEdge`.
  You can't write signals after `ReadOnly()` until the next `RisingEdge`.
- **`await ReadOnly()` needs the brackets.** `await ReadOnly` (without them) raises a TypeError.
- **A PASS only means nothing failed.** Break your design on purpose once and confirm the test
  FAILS (see `pipe3_broken` below). A check that can never fail is worse than no check.
- **Verilator is stricter than Icarus** (for example width mismatches): read the first warning and fix
  the RTL rather than silencing it.
- **Random runs:** cocotb prints the seed at the start ("Seeding Python random module with N").
  To repeat a failing run exactly, rerun with that seed (cocotb 2.x: `COCOTB_RANDOM_SEED=N make`).
 
## Proof the toolkit catches real bugs
 
`tb/common/example/pipe3_broken.sv` has one deliberate bug in the stall logic (`en = !v2 || out_ready` instead of `!v3`).
 
```bash
cd tb/common/example
make                                   # pipe3:        PASS (200 items, random stalls)
make TOP=pipe3_broken    # pipe3_broken: FAIL ("hold rule broken: receiver was stalled on …")
make clean
```
 
## Status
 
| Test | Result |
|---|---|
| `tb/hdmi` (default `TOP=vga_timing`) | PASS (counter wrap + hsync width/position) |
| `tb/hdmi` with `TOP=color_bars` | PASS (all 8 bar edges + blanking) |
| `tb/common/example` | PASS; `TOP=pipe3_broken` correctly FAILS |
 
Not set up yet: waveform dumping. 