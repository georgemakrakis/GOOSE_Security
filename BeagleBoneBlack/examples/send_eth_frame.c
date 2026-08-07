#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/ether.h>
#include <net/if.h>
#include <arpa/inet.h>
#include <linux/if_packet.h>
#include <net/ethernet.h>
#include <sys/ioctl.h>

#define ETH_P_TEST 0x8888  // Custom EtherType for testing
#define PAYLOAD_SIZE 64    // Small payload for testing

// Function to get the MAC address of an interface
int get_mac_address(const char *ifname, unsigned char *mac) {
    int sockfd;
    struct ifreq ifr;

    sockfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sockfd < 0) {
        perror("socket");
        return -1;
    }

    strncpy(ifr.ifr_name, ifname, IFNAMSIZ - 1);
    if (ioctl(sockfd, SIOCGIFHWADDR, &ifr) < 0) {
        perror("ioctl");
        close(sockfd);
        return -1;
    }

    memcpy(mac, ifr.ifr_hwaddr.sa_data, 6);
    close(sockfd);
    return 0;
}

int main() {
    int sockfd;
    struct sockaddr_ll addr;
    unsigned char buffer[ETH_HLEN + PAYLOAD_SIZE]; // Ethernet header + payload
    char ifname[] = "eth0"; // Default Ethernet interface on BBB

    unsigned char dest_mac[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff}; // Broadcast MAC, can use multicast ones later


    unsigned char src_mac[6];
    if (get_mac_address(ifname, src_mac) < 0) {
        fprintf(stderr, "Failed to get MAC address for %s\n", ifname);
        exit(1);
    }

    // Create a raw socket
    sockfd = socket(AF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
    if (sockfd < 0) {
        perror("socket");
        exit(1);
    }

    // Bind the socket to the Ethernet interface
    memset(&addr, 0, sizeof(addr));
    addr.sll_family = AF_PACKET;
    addr.sll_protocol = htons(ETH_P_ALL);
    addr.sll_ifindex = if_nametoindex(ifname);
    if (bind(sockfd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(sockfd);
        exit(1);
    }

    // Fill the Ethernet header
    struct ethhdr *eth = (struct ethhdr *)buffer;
    memcpy(eth->h_dest, dest_mac, 6);
    memcpy(eth->h_source, src_mac, 6);
    eth->h_proto = htons(ETH_P_TEST);  // Custom EtherType

    // Fill the payload with dummy data
    memset(buffer + ETH_HLEN, 0xAA, PAYLOAD_SIZE); // Fill payload with 0xAA

    // Send the frame
    if (sendto(sockfd, buffer, ETH_HLEN + PAYLOAD_SIZE, 0, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("sendto");
        close(sockfd);
        exit(1);
    }

    printf("Ethernet frame sent to MAC: %02x:%02x:%02x:%02x:%02x:%02x\n",
        dest_mac[0], dest_mac[1], dest_mac[2], dest_mac[3], dest_mac[4], dest_mac[5]);

    close(sockfd);
    return 0;
}