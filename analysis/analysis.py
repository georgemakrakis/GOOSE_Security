import glob
import os
from itertools import chain


def read_files_by_pattern(directory, pattern, encoding='utf-8'):
    file_paths = glob.glob(os.path.join(directory, pattern))
    file_contents = []

    for file_path in file_paths:
        with open(file_path, 'r', encoding=encoding) as file:
            file_contents = [float(line.strip()) for line in file.readlines()]
            # file_contents.append(lines)

    # "Hack" to remove the first packet from publisher and receiver (omnipresent) since it causes too much overhead.
    return file_contents[1:]

def main(algos=[""], num_entries=["3"]) -> int:

    print("*" * 32)
    print(f"Results for algos: {algos} and num_entries: {num_entries}")
    print("*" * 32)
    
    entities = ["publisher", "receiver"]

    for algo in algos:
        for entries in num_entries:
            for entity in entities:    
            
                directory = "./results/"
                # directory = "./results/2026-02-08"

                pattern = f"{entity}_{algo}_{entries}_*.txt"

                contents = read_files_by_pattern(directory, pattern)
                avg_usec = (sum(contents) / len(contents)) * 1000
                print(f"AVG for {entity}_{algo}_{entries}: {avg_usec} usec")

                # for i, file_lines in enumerate(contents, 1):
                #     print(f"Contents of file {i}:")
                #     for line in file_lines:
                #         print(line)
                #     print()
            print("")

    return 0

if __name__ == '__main__':
    algos = ["none", "hmac", "gmac", "blake2b", "blake2s", "ascon"]
    # algos = ["none", "hmac", "gmac", "blake2b", "ascon"]
    # algos = ["hmac", "ascon"]
    # algos = ["hmac"]

    # String as number since the GOOSE program will convert it to integer.
    num_entries = ["3", "4", "5", "6"]
    # num_entries = ["3", "4"]
    # num_entries = ["3"]

    
    main(algos=algos, num_entries=num_entries)