import os
import sys
import threading
import time
from mininet.topo import Topo
from mininet.net import Mininet
from mininet.node import OVSSwitch, Controller, RemoteController
from mininet.cli import CLI
from mininet.link import TCLink
from mininet.log import setLogLevel, info

class simple_topo( Topo ):
    "Simple topology with two hosts and a switch."

    def build( self ):

        self.IEDs = {
            "IED_1": [],
            "IED_2": []
        }

        IEDs_keys = list(self.IEDs.keys())

        switch1 = self.addSwitch( "s1")

        for i in range(len(self.IEDs)):
            self.IEDs[IEDs_keys[i]].append(f"192.168.1.{i+2}/24")
            self.IEDs[IEDs_keys[i]].append(f"00:00:00:00:00:{i+2}")

            IED = self.addHost( IEDs_keys[i], ip=self.IEDs[IEDs_keys[i]][0], mac=self.IEDs[IEDs_keys[i]][1], port1=0, port2=i+1)
            self.addLink( IED, switch1, cls=TCLink, bw=100)

# topos = { "simple_topo": ( lambda: simple_topo() ) }

def main(scenario="hmac"):

    topo = simple_topo()
    net = Mininet(topo, build=False, waitConnected=True )
    control = RemoteController("c0", ip="127.0.0.1", port=6633) 
    net.addController(control)
    net.build()
    net.start()


    # Pre-populate ARP caches
    h1, h2 = net.get("IED_1", "IED_2")

    # Add ARP entries for h1 and h2
    h1.setARP(ip="192.168.1.3", mac="00:00:00:00:00:03")
    h2.setARP(ip="192.168.1.2", mac="00:00:00:00:00:02")

    # Print ARP caches for verification
    info("*** ARP cache for IED_1:\n")
    print(h1.cmd("arp -n"))
    info("*** ARP cache for IED_2:\n")
    print(h2.cmd("arp -n"))

    CLI(net)

    # time.sleep(60)

    net.stop()
    return

if __name__ == "__main__":
    try:
        scenario = sys.argv[1] # should be the crypto algo?
    except ValueError as er:
        print("Provided arg is not a number.")
        exit(1)
    
    main(scenario=scenario)