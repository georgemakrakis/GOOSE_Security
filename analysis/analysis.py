import csv
import glob
import os
from itertools import chain


def read_files_by_pattern(directory, pattern, encoding='utf-8'):
    file_paths = glob.glob(os.path.join(directory, pattern))
    file_contents = []

    for file_path in file_paths:
        with open(file_path, 'r', encoding=encoding, newline='') as file:
            # file_contents = [float(line.strip()) for line in file.readlines()]
            
            # TODO: Check for heare here as well?
            reader = csv.reader(file, delimiter=',')
            headings = next(reader)
            # TODO: shall that be a dictionary instead of tuple?
            file_contents = [ (float(row[0]), int(row[1])) for row in reader]
            if len(file_contents) != 1000:
                print (f"Issue with length of data in {file_path}")
                return []
            # for row in reader:
            #     print(row)

    # "Hack" to remove the first packet from publisher and receiver (omnipresent) since it causes too much overhead.
    return file_contents[1:]

def main(algos=[""], num_entries=["3"]) -> int:

    print("*" * 32)
    print(f"Results for algos: {algos} and num_entries: {num_entries}")
    print("*" * 32)
    
    entities = ["publisher", "receiver"]

    for algo in algos:
        for entries in num_entries:
            timestamps_publisher = []
            timestamps_receiver = []
            for entity in entities:    
            
                # directory = "./results/"
                directory = "./results/2026-02-16/"

                pattern = f"{entity}_{algo}_{entries}_*.csv"

                contents = read_files_by_pattern(directory, pattern)
                
                if entity == "publisher":
                    timestamps_publisher = [result[1] for result in contents]
                else:
                    timestamps_receiver = [result[1] for result in contents]

                avg_usec = (sum([result[0] for result in contents]) / len([result[0] for result in contents])) * 1000
                print(f"AVG for {entity}_{algo}_{entries}: {avg_usec} usec")

                # for i, file_lines in enumerate(contents, 1):
                #     print(f"Contents of file {i}:")
                #     for line in file_lines:
                #         print(line)
                #     print()
            
            # TODO: here compare the timestamps and print the tranmission delay
            if len(timestamps_publisher) == len(timestamps_receiver):
                transmission_delays = [timestamp_receiver - timestamp_publisher for timestamp_publisher, timestamp_receiver in zip(timestamps_publisher, timestamps_receiver)]
                avg_transmission_delay = (sum(transmission_delays) / len(transmission_delays))
                print(f"AVG TRANSMISSION delay for {algo}_{entries}: {avg_transmission_delay} usec")

            print("")

    return 0

if __name__ == '__main__':
    algos = ["none", "hmac", "gmac", "blake2b", "blake2s", "ascon"]
    # algos = ["none", "hmac", "gmac", "blake2b", "ascon"]
    # algos = ["hmac", "ascon"]
    # algos = ["ascon"]

    # String as number since the GOOSE program will convert it to integer.
    num_entries = ["3", "4", "5", "6"]
    # num_entries = ["3", "4"]
    # num_entries = ["3"]

    
    main(algos=algos, num_entries=num_entries)