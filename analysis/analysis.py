import csv
from datetime import datetime
import glob
import os
from itertools import chain
import numpy as np
import matplotlib.pyplot as plt

sizes_mapping = {
    "3": "size_3_161",
    "15": "size_15_209",
    "30": "size_30_269",
}

algos_case_mapping = {
    "none": "None",
    "hmac": "HMAC-SHA256",
    "blake2b": "BLAKE2b",
    "blake2s": "BLAKE2s",
    "ascon": "ASCON-MAC"
}

def init_csv(filename):
    with open(filename, "w", newline="") as csvfile:
        fieldnames = ["algo", "gen_avg_time", "proc_avg_time", "trans_avg_time", "e2e_avg_time",
                      "gen_std", "gen_var", 
                      "proc_std", "proc_var", 
                      "trans_std", "trans_var", 
                      "e2e_std", "e2e_var"]
        writer = csv.DictWriter(csvfile, fieldnames=fieldnames)

        writer.writeheader()

def save_to_csv(filename, algo, gen_avg_time, gen_std, gen_var, proc_avg_time, proc_std, proc_var, trans_avg_time, trans_std, trans_var, e2e_avg_time, e2e_std, e2e_var):
    
    with open(filename, "a", newline="") as csvfile:
        spamwriter = csv.writer(csvfile, delimiter=",")
        spamwriter.writerow([algo, gen_avg_time, proc_avg_time, trans_avg_time, e2e_avg_time, 
                            gen_std, gen_var, proc_std, proc_var, 
                            trans_std, trans_var, 
                            e2e_std, e2e_var])

    return

def read_intermediate_results():
    directory = "./analysis"
    pattern = "*.csv"
    encoding='utf-8'
    file_paths = glob.glob(os.path.join(directory, pattern))

    for file_path in file_paths:
        with open(file_path, 'r', encoding=encoding, newline='') as file:
            reader = csv.DictReader(file)

            print(f"FILE: {file_path}")

            for row in reader:
                print(
                    f"{row['algo']} & "
                    f"{float(row['gen_avg_time']):.6f} & "
                    f"{float(row['gen_std']):.6f} & "
                    f"{float(row['gen_var']):.6f} & "
                    f"{float(row['proc_avg_time']):.6f} & "
                    f"{float(row['proc_std']):.6f} & "
                    f"{float(row['proc_var']):.6f} \\\\"
                )

def get_std_var(list_of_interest):
    return np.std(list_of_interest), np.var(list_of_interest)

def plot_mean_true_net_latency_frame_size(means,
                                                ylabel="Mean True Net Latency (ms)",
                                                filename="mean_workaround_net_latency.png"):
    fig, ax = plt.subplots(figsize=(9, 6))

    markers = ['o', 's', '^', 'D', 'x']
    linestyles = ['-', '--', '-.', ':', '-']
    frame_sizes = [161, 209, 269]

    for i, (algo, values) in enumerate(means.items()):

        algo_label = algos_case_mapping[algo]

        if values:
            ax.plot(
                frame_sizes,
                values,
                marker=markers[i % len(markers)],
                linestyle=linestyles[i % len(linestyles)],
                linewidth=1.8,
                markersize=7,
                label=algo_label
            )

    ax.set_xlabel("Frame size (bytes)")
    ax.set_ylabel(ylabel)
    ax.set_xticks(frame_sizes)

    ax.grid(axis='both', linestyle=':', linewidth=0.8, alpha=0.7)
    ax.set_axisbelow(True)

    ax.legend(loc="upper left", frameon=True)
    fig.tight_layout()

    fig.savefig(filename, dpi=400, bbox_inches="tight")
    return fig, ax

def plot_gen_proc_overhead_stacked(gen_overhead_means, proc_overhead_means,
                          ylabel="Overhead (ms)",
                          filename="overhead_stacked.png"):

    algos = list(gen_overhead_means.keys())

    gen_values = [gen_overhead_means[algo] for algo in algos]
    proc_values = [proc_overhead_means[algo] for algo in algos]

    x = np.arange(len(algos))

    fig, ax = plt.subplots(figsize=(9, 6))

    # Generation part
    ax.bar(
        x,
        gen_values,
        label="Generation",
        hatch="///",
        edgecolor="black"
    )

    # Processing part stacked on top
    ax.bar(
        x,
        proc_values,
        bottom=gen_values,
        label="Processing",
        hatch="\\\\\\",
        edgecolor="black"
    )

    algos_labels = list(algos_case_mapping.values())

    # ax.set_xlabel("Algorithm", fontsize=15)
    ax.set_ylabel(ylabel, fontsize=15)
    ax.set_xticks(x)
    ax.set_xticklabels(algos_labels[1:])

    ax.tick_params(axis='both', which='major', labelsize=15)
    ax.tick_params(axis='both', which='minor', labelsize=15)

    ax.set_ylim(0, 0.16)

    ax.legend()

    ax.grid(
        axis="y",
        linestyle=":",
        linewidth=0.8,
        alpha=0.7
    )

    ax.set_axisbelow(True)

    fig.tight_layout()

    fig.savefig(filename, dpi=400, bbox_inches="tight")

    return fig, ax

def plot_mean_e2e_latency_frame_size(means,
                          ylabel="Mean E2E latency (ms)",
                          filename="mean_e2e_latency.png"):

    fig, ax = plt.subplots(figsize=(9, 6))

    markers = ['o', 's', '^', 'D', 'x']
    linestyles = ['-', '--', '-.', ':', '-']

    frame_sizes = [161, 209, 269]

    for i, (algo, values) in enumerate(means.items()):

        algo_label = algos_case_mapping[algo]

        ax.plot(
            frame_sizes,
            values,
            marker=markers[i % len(markers)],
            linestyle=linestyles[i % len(linestyles)],
            linewidth=1.8,
            markersize=7,
            label=algo_label
        )

    ax.set_xlabel("Frame size (bytes)")
    ax.set_ylabel(ylabel)

    ax.set_xticks(frame_sizes)

    ax.grid(
        axis='both',
        linestyle=':',
        linewidth=0.8,
        alpha=0.7
    )

    ax.set_axisbelow(True)

    # Put algorithm labels inside the plot
    ax.legend(
        loc="upper left",
        frameon=True
    )

    fig.tight_layout()

    fig.savefig(
        filename,
        dpi=400,
        bbox_inches="tight"
    )

    return fig, ax

def create_boxplots(all_data, labels=None, ylabel="Value",
                    title="Box Plot", filename="boxplots.png"):

    if labels is None:
        labels = [f"Data {i + 1}" for i in range(len(all_data))]

    # Create Figure and Axes
    fig, ax = plt.subplots(figsize=(10, 6))

    # Create box plots
    bp = ax.boxplot(
        all_data,
        labels=labels,
        patch_artist=True,
        showfliers=False,
        whis=1.5
    )

    # Different patterns for each box
    hatches = ['/', '\\', 'x', '.', '*', '-', '+', 'o']
    # Light colors to keep pattens still visible.
    colors = ['lightblue', 'lightgreen', 'lightcoral', 'khaki', 'plum', 'lightgray']

    for i, box in enumerate(bp['boxes']):
        box.set_facecolor(colors[i % len(colors)])
        box.set_hatch(hatches[i % len(hatches)])
        box.set_edgecolor('black')
        box.set_linewidth(1.2)

    # Make median clearly visible
    for median in bp['medians']:
        median.set_color('black')
        median.set_linewidth(2)

    # Make whiskers and caps clearly visible
    for whisker in bp['whiskers']:
        whisker.set_color('black')
        whisker.set_linewidth(1.2)

    for cap in bp['caps']:
        cap.set_color('black')
        cap.set_linewidth(1.2)

    # Make outliers clearly visible
    # for flier in bp['fliers']:
    #     flier.set_marker('o')
    #     flier.set_markerfacecolor('white')
    #     flier.set_markeredgecolor('black')
    #     flier.set_markersize(5)

    # ax.set_xlabel("Algorithm", fontsize=15)
    ax.set_ylabel(ylabel, fontsize=15)
    ax.set_title(title)

    ax.tick_params(axis='both', which='major', labelsize=15)
    ax.tick_params(axis='both', which='minor', labelsize=15)

   
    ax.set_ylim(0, 1.3)
    # ax.set_ylim(0, 2)

    # Improve readability
    ax.grid(axis='y', linestyle=':', linewidth=0.8, alpha=0.7)
    ax.set_axisbelow(True)

    # Save figure
    fig.savefig(
        filename,
        dpi=400,
        bbox_inches='tight'
    )

    return fig, ax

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
            if len(file_contents) != 10000:
            # if len(file_contents) < 1000:
                print (f"Issue with length of data in {file_path}. Len is: {len(file_contents)}")
                return []
            # for row in reader:
            #     print(row)

    # "Hack" to remove the first packet from publisher and receiver (omnipresent) since it causes too much overhead.
    return file_contents[1:]

def main(algos=[""], num_entries=["3"], time_proto="npt", devices=["BBB", "RPi"], comparison="device") -> int:

    true_means = {algo: [] for algo in algos}
    clock_offsets = {algo: [] for algo in algos}
    
    # 1. ADDED: Dictionary to store raw transmission delays for both directions
    all_trans_delays = {}

    now = datetime.now()
    dt_string = now.strftime("%d-%m-%Y_%H%M%S")

    for device in devices:
        print("*" * 32)
        print(f"Device {device} - Results for algos: {algos} and num_entries: {num_entries}")
        print("*" * 32)
        
        entities = ["publisher", "receiver"]

        e2e_means = {
            "none": [],
            "hmac": [],
            "blake2b": [],
            "blake2s": [],
            "ascon": [],
        }

        gen_overhead_means = {
            "hmac": 0,
            "blake2b": 0,
            "blake2s": 0,
            "ascon": 0,
        }

        proc_overhead_means = {
            "hmac": 0,
            "blake2b": 0,
            "blake2s": 0,
            "ascon": 0,
        }
            
        for entries in num_entries:
            print("********************************")
            csv_filename = f"./analysis/{device}_{entries}_{dt_string}.csv"
            init_csv(csv_filename)
            all_data_e2e = []

            all_gen_proc_ratios = []

            gen_baseline = 0
            proc_baseline = 0

            for algo in algos:
                timestamps_publisher = []
                timestamps_receiver = []

                e2e = []
                gen_times = []
                proc_times = []
                transmission_delays = []

                # for entity in entities:    

                #     # get the correct folder for each byte size
                #     size_folder = sizes_mapping[entries]
                
                #     # directory = "./results/"
                #     directory = f"./analysis/{time_proto}/publisher_subscriber_separate/{device}/{size_folder}"

                #     pattern = f"{entity}_{algo}_{entries}_*.csv"

                #     contents = read_files_by_pattern(directory, pattern)

                #     avg_msec = (sum([result[0] for result in contents]) / len([result[0] for result in contents]))
                #     print(f"AVG for {entity}_{algo}_{entries}: {avg_msec} msec")
                #     # print(f"AVG for {entity}_{algo}_{entries}: {avg_msec * 1000} usec")
                #     print("Box Plot Stats:")
                #     stats = np.percentile([result[0] for result in contents], [0, 25, 50, 75, 100])
                #     print(stats)
                    
                #     print("")

                #     if entity == "publisher":
                #         gen_times = [result[0] for result in contents]
                #     elif entity == "receiver":
                #         proc_times = [result[0] for result in contents]

                #     # for i, file_lines in enumerate(contents, 1):
                #     #     print(f"Contents of file {i}:")
                #     #     for line in file_lines:
                #     #         print(line)
                #     #     print()
                
                
                counterpart_device = ""
                entity = "receiver"
                counterpart_entity = "publisher"
                if (device == "BBB"):
                    counterpart_device = "RPi"
                elif (device == "RPi"):
                    counterpart_device = "BBB"
                    
                size_folder = sizes_mapping[entries]                 
                
                # directory = f"./analysis/{time_proto}/publisher_subscriber_separate/{device}/{size_folder}"
                directory = f"./analysis/{time_proto}_10k/publisher_subscriber_separate/{device}/{size_folder}"

                # directory = f"./analysis/{time_proto}_test_3/{device}"
                # directory = f"./analysis/{time_proto}_old/publisher_subscriber_separate/{device}/{size_folder}"
                pattern = f"{entity}_{algo}_{entries}_*.csv"
                contents_device = read_files_by_pattern(directory, pattern)

                if (comparison == "e2e"):
                    # directory = f"./analysis/{time_proto}/publisher_subscriber_separate/{counterpart_device}/{size_folder}"
                    directory = f"./analysis/{time_proto}_10k/publisher_subscriber_separate/{counterpart_device}/{size_folder}"

                # directory = f"./analysis/{time_proto}_test_3/{counterpart_device}"
                # directory = f"./analysis/{time_proto}_old/publisher_subscriber_separate/{counterpart_device}/{size_folder}"
                pattern = f"{counterpart_entity}_{algo}_{entries}_*.csv"
                contents_coutnerpart = read_files_by_pattern(directory, pattern)

                avg_msec_gen = 0
                gen_times = []

                
                avg_msec_gen = (sum([result[0] for result in contents_coutnerpart]) / len([result[0] for result in contents_coutnerpart]))
                gen_times = [result[0] for result in contents_coutnerpart]
                
                
                gen_std, gen_var = get_std_var(gen_times)

                print(f"AVG for Generation {algo}_{entries}: {avg_msec_gen} msec")
                print(f"STD and VAR for Generation {algo}_{entries}: {gen_std.astype(str)}, {gen_var.astype(str)}")

                # When comparing for each device, use the following

                if algo == "none":
                    gen_baseline = avg_msec_gen
                else:
                    gen_overhead_means[algo] = avg_msec_gen - gen_baseline

                avg_msec_proc = (sum([result[0] for result in contents_device]) / len([result[0] for result in contents_device]))
                print(f"AVG for Processing  {algo}_{entries}: {avg_msec_proc} msec")
                # print("Box Plot Stats:")
                # stats = np.percentile([result[0] for result in contents_device], [0, 25, 50, 75, 100])
                # print(stats)

                proc_times = [result[0] for result in contents_device]

                proc_std, proc_var = get_std_var(proc_times)
                print(f"STD and VAR for Processing {algo}_{entries}: {proc_std.astype(str)}, {proc_var.astype(str)}")

                if algo == "none":
                    proc_baseline = avg_msec_proc
                else:
                    proc_overhead_means[algo] = avg_msec_proc - proc_baseline

                gen_proc_ratios = [(gen_time/proc_time) for gen_time, proc_time in zip([result[0] for result in contents_coutnerpart], [result[0] for result in contents_device])]
                avg_gen_proc_ratio = (sum(gen_proc_ratios) / len([result[0] for result in contents_device]))

                transmission_delays = []
                avg_transmission_delay = None
                trans_std = None
                trans_var = None
                avg_E2E_delay = None
                e2e_std = None
                e2e_var = None
                if (comparison == "e2e"):
                    timestamps_publisher = [result[1] for result in contents_coutnerpart]
                    timestamps_receiver = [result[1] for result in contents_device]
                    
                    if len(timestamps_publisher) == len(timestamps_receiver):
                        transmission_delays = [ ( (timestamp_receiver - timestamp_publisher) * 0.001) for timestamp_publisher, timestamp_receiver in zip(timestamps_publisher, timestamps_receiver)]
                        avg_transmission_delay = (sum(transmission_delays) / len(transmission_delays))
                        # print(f"AVG TRANSMISSION delay for message flow {counterpart_device} --> {device} with {algo}_{entries}: {avg_transmission_delay * 1000} usec")
                        print(f"AVG TRANSMISSION delay for message flow {counterpart_device} --> {device} with {algo}_{entries}: {avg_transmission_delay} msec")

                        # TODO: Here calc the values to create the box plots i.e. min, first quart, median, third quart, max
                        # print("Box Plot Stats:")
                        # stats = np.percentile(transmission_delays, [0, 25, 50, 75, 100])
                        # print(stats)

                        # 2. ADDED: Store directional transmission delays for workaround calculation
                        all_trans_delays[(device, entries, algo)] = transmission_delays

                        trans_std, trans_var = get_std_var(transmission_delays)
                        print(f"STD and VAR for Transmission {algo}_{entries}: {trans_std.astype(str)}, {trans_var.astype(str)}")

                    for i, entry in enumerate(gen_times):
                        e2e.append(gen_times[i] + proc_times[i] + transmission_delays[i])

                    avg_E2E_delay = (sum(e2e) / len(e2e))
                    print(f"AVG E2E delay for mssage flow {counterpart_device} --> {device} with {algo}_{entries}: {avg_E2E_delay} msec")

                    e2e_std, e2e_var = get_std_var(e2e)
                    print(f"STD and VAR for E2E Delay {algo}_{entries}: {e2e_std.astype(str)}, {e2e_var.astype(str)}")
                    print("")

                save_to_csv(csv_filename, algo, avg_msec_gen, gen_std, gen_var, avg_msec_proc, proc_std, proc_var, avg_transmission_delay, trans_std, trans_var, avg_E2E_delay, e2e_std, e2e_var)

                all_data_e2e.append(e2e)
                all_gen_proc_ratios.append(gen_proc_ratios)

                e2e_means[algo].append(avg_E2E_delay)

            plot_gen_proc_overhead_stacked(gen_overhead_means=gen_overhead_means, proc_overhead_means=proc_overhead_means, 
                                        ylabel="Overhead (ms)",
                                        filename=f"./analysis/stacked_{device}_{entries}_{dt_string}.png")
            
            # create_boxplots(all_data_e2e, algos, "Latency (ms)", "", f"./analysis/box_{device}_{entries}_{dt_string}.png")

            create_boxplots(all_gen_proc_ratios, list(algos_case_mapping.values()), "Generation-to-Processing Ratio", "", f"./analysis/box_RATIOS_{device}_{entries}_{dt_string}.png")

        
        # plot_mean_e2e_latency_frame_size(means=e2e_means, filename=f"./analysis/line_{device}_{entries}_{dt_string}.png")

    # 3. ADDED: Calculate True Network Latency across devices & generate comparison plot
    # if len(devices) >= 2:
    #     dev1, dev2 = devices[0], devices[1]
    #     for algo in algos:
    #         for entries in num_entries:
    #             d1 = all_trans_delays.get((dev1, entries, algo), [])
    #             d2 = all_trans_delays.get((dev2, entries, algo), [])
    #             if d1 and d2:
    #                 min_len = min(len(d1), len(d2))
    #                 true_net_delays = [(d1[i] + d2[i]) / 2.0 for i in range(min_len)]
    #                 avg_true_net = sum(true_net_delays) / len(true_net_delays)
    #                 true_means[algo].append(avg_true_net)

    #     plot_mean_true_net_latency_frame_size(
    #         means=true_means, 
    #         ylabel="Mean True Net Latency (ms)",
    #         filename=f"./analysis/line_true_net_latency_{dt_string}.png"
    #     )


    read_intermediate_results()
    return 0

if __name__ == '__main__':
    algos = ["none", "hmac", "blake2b", "blake2s", "ascon"]
    # algos = ["none", "hmac", "gmac", "blake2b", "blake2s", "ascon"]
    # algos = ["none", "hmac", "gmac", "blake2b", "ascon"]
    # algos = ["hmac", "ascon"]
    # algos = ["ascon"]
    # algos = ["none"]

    # String as number since the GOOSE program will convert it to integer.
    num_entries = ["3", "15", "30"]

    # num_entries = ["3"]
    # num_entries = ["15"]
    # num_entries = ["30"]

    # device = "BBB"
    # device = "RPi"

    devices  = ["BBB","RPi"]

    # time_proto = "ntp"
    time_proto = "ptp"

    comparison = "device"
    # comparison = "e2e"
    
    main(algos=algos, num_entries=num_entries, time_proto=time_proto, devices=devices, comparison=comparison)