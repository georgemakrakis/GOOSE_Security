from ryu.base import app_manager
from ryu.controller import ofp_event
from ryu.controller.handler import CONFIG_DISPATCHER, MAIN_DISPATCHER
from ryu.controller.handler import set_ev_cls
from ryu.ofproto import ofproto_v1_3
from ryu.lib.packet import packet, ethernet, ether_types, ipv4

class SimpleMininetApp(app_manager.RyuApp):
    OFP_VERSIONS = [ofproto_v1_3.OFP_VERSION]

    def __init__(self, *args, **kwargs):
        super(SimpleMininetApp, self).__init__(*args, **kwargs)
        self.mac_to_port = {}

    @set_ev_cls(ofp_event.EventOFPSwitchFeatures, CONFIG_DISPATCHER)
    def switch_features_handler(self, ev):
        datapath = ev.msg.datapath
        ofproto = datapath.ofproto
        parser = datapath.ofproto_parser

        # Install table-miss flow entry
        match = parser.OFPMatch()
        actions = [parser.OFPActionOutput(ofproto.OFPP_CONTROLLER, ofproto.OFPCML_NO_BUFFER)]
        inst = [parser.OFPInstructionActions(ofproto.OFPIT_APPLY_ACTIONS, actions)]
        mod = parser.OFPFlowMod(datapath=datapath, priority=0, match=match, instructions=inst)
        datapath.send_msg(mod)

        # Install proactive flows for known IPs/MACs
        self.install_proactive_flows(datapath)

    def install_proactive_flows(self, datapath):
        parser = datapath.ofproto_parser
        ofproto = datapath.ofproto

        # Define known hosts: IP, MAC, and switch port
        known_hosts = [
            {"ip": "192.168.1.2", "mac": "00:00:00:00:00:02", "port": 1},
            {"ip": "192.168.1.3", "mac": "00:00:00:00:00:03", "port": 2},
            {"ip": "192.168.1.4", "mac": "00:00:00:00:00:04", "port": 3},
        ]

        # Install bidirectional flows between all pairs of hosts
        for src_host in known_hosts:
            for dst_host in known_hosts:
                if src_host != dst_host:  # Avoid installing flows for the same host
                    # Match on source and destination IP/MAC
                    match = parser.OFPMatch(
                        eth_type=ether_types.ETH_TYPE_IP,
                        ipv4_src=src_host["ip"],
                        ipv4_dst=dst_host["ip"],
                        eth_src=src_host["mac"],
                        eth_dst=dst_host["mac"]
                    )
                    # Forward to the destination port
                    actions = [parser.OFPActionOutput(dst_host["port"])]
                    inst = [parser.OFPInstructionActions(ofproto.OFPIT_APPLY_ACTIONS, actions)]
                    # Install the flow
                    mod = parser.OFPFlowMod(
                        datapath=datapath,
                        priority=100,  # High priority to override table-miss
                        match=match,
                        instructions=inst
                    )
                    datapath.send_msg(mod)
                    self.logger.info(f"Installed proactive flow: {src_host['ip']} -> {dst_host['ip']} (port={dst_host['port']})")

        multicast_addresses = [
            {"publisher":"00:00:00:00:00:02", "address": "01:0c:cd:01:00:01", "port": 1}
        ]

        for publisher in multicast_addresses:            
            # Match on source and destination IP/MAC
            match = parser.OFPMatch(
                # eth_type = 0x0800,
                eth_type = 0x88b8,
                # eth_type = ether_types.ETH_TYPE_8021Q,
                eth_src=publisher["publisher"],
                eth_dst=publisher["address"]
            )

            # Forward to the destination port
            if publisher["port"] == 1:
                actions = [parser.OFPActionOutput(2)]
            elif publisher["port"] == 2:
                actions = [parser.OFPActionOutput(1)]

            inst = [parser.OFPInstructionActions(ofproto.OFPIT_APPLY_ACTIONS, actions)]
            # Install the flow
            mod = parser.OFPFlowMod(
                datapath=datapath,
                priority=101,  # High priority to override table-miss
                match=match,
                instructions=inst
            )
            datapath.send_msg(mod)
            self.logger.info(f"MULTICAST")
            self.logger.info(f"Installed proactive flow: {publisher['publisher']} -> {publisher['address']}")

        # TODO: add flows for UDP traffic to both hosts


    @set_ev_cls(ofp_event.EventOFPPacketIn, MAIN_DISPATCHER)
    def packet_in_handler(self, ev):
        msg = ev.msg
        datapath = msg.datapath
        ofproto = datapath.ofproto
        parser = datapath.ofproto_parser
        in_port = msg.match['in_port']

        pkt = packet.Packet(msg.data)
        eth = pkt.get_protocols(ethernet.ethernet)[0]

        # Ignore LLDP packets
        if eth.ethertype == ether_types.ETH_TYPE_LLDP:
            return

        # Learn the MAC address
        dpid = datapath.id
        self.mac_to_port.setdefault(dpid, {})
        self.mac_to_port[dpid][eth.src] = in_port

        # If the destination MAC is known, install a flow
        if eth.dst in self.mac_to_port[dpid]:
            out_port = self.mac_to_port[dpid][eth.dst]
            match = parser.OFPMatch(in_port=in_port, eth_dst=eth.dst, eth_src=eth.src)
            actions = [parser.OFPActionOutput(out_port)]
            inst = [parser.OFPInstructionActions(ofproto.OFPIT_APPLY_ACTIONS, actions)]
            mod = parser.OFPFlowMod(datapath=datapath, priority=1, match=match, instructions=inst)
            datapath.send_msg(mod)
            self.logger.info(f"Installed flow for {eth.src} -> {eth.dst} (out_port={out_port})")
        else:
            # Flood if the destination MAC is unknown
            actions = [parser.OFPActionOutput(ofproto.OFPP_FLOOD)]
            out = parser.OFPPacketOut(
                datapath=datapath,
                buffer_id=msg.buffer_id,
                in_port=in_port,
                actions=actions,
                data=msg.data
            )
            datapath.send_msg(out)
            self.logger.info(f"Flooded packet for unknown MAC: {eth.dst}")
