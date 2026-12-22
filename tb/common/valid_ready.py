import random 
import csv
from cocotb.triggers import RisingEdge,ReadOnly

class Driver:
    def __init__(self, clk, valid, data, ready, idle_prob=0.3):
        self.clk, self.valid, self.data, self.ready = clk, valid, data, ready
        self.idle_prob=idle_prob
        self.valid.value = 0
    async def send(self,items):
        for item in items:
            while(random.random()<self.idle_prob):
                self.valid.value=0
                await RisingEdge(self.clk)
            self.valid.value=1
            self.data.value=item
            while True:
                await ReadOnly()
                accepted=int(self.ready.value)==1
                await RisingEdge(self.clk)
                if accepted:break
        self.valid.value=0
class Monitor:
    def __init__(self,clk,valid,data,ready,ready_prob=0.7):
        self.clk, self.valid, self.data, self.ready = clk, valid, data, ready
        self.ready_prob=ready_prob
        self.received=[]
        self.ready.value = 0
    async def run(self):
        stalled =None
        while True:
            if(random.random()<self.ready_prob):
                self.ready.value=1
            else:
                self.ready.value=0
            await ReadOnly()
            v=int(self.valid.value)
            if v:
                d=int(self.data.value)
            else:
                d=None
            r=int(self.ready.value)
            if stalled is not None:
                assert (v==1 and d==stalled),f"hold rule broken: receiver was stalled on {stalled}, but now valid={v}, data={d}"
            if v and r:
                self.received.append(d)
                stalled=None
            elif v:
                stalled=d
            else:
                stalled=None
            await RisingEdge(self.clk)
def _num(v):
    try:
        return int(v)
    except ValueError:
        return v
def load_csv(path):
    with open(path) as f:
        return [{k:_num(v) for k, v in row.items()} for row in csv.DictReader(f)]
def check(expected,actual):
    for i,(e,a) in enumerate(zip(expected,actual)):
        assert e==a,f"output item{i} expected {e} got {a}"
    assert len(expected)==len(actual),f"the lengths differ expected-{len(expected)} actual-{len(actual)}"
async def drain(clk, mon, count, max_cycles):
    """Wait until mon has received `count` items, or give up after max_cycles clocks."""
    
    for _ in range(max_cycles):              # try at most max_cycles times
        if len(mon.received) >= count:       # 1. got everything? stop waiting now
            return
        await RisingEdge(clk)       