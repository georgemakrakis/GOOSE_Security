import os
import signal
import subprocess
import threading
import time

handle_1 = None
handle_2 = None


def run_process(program_command, program_type, wait_time):
 
    
    global handle_1
    global handle_2
    output = None
    if program_type == "controller":
        try:
            handle_1 = subprocess.Popen(program_command, stdout=subprocess.PIPE, preexec_fn=os.setsid)
            output = handle_1.stdout.read()
            rc = handle_1.wait(timeout=wait_time)   # at this point, if process is killed, the thread exits
            print("DEVICE PROGRAM {0}", rc)
        except subprocess.TimeoutExpired:
            print("Timeout for device, terminating ...")
            os.killpg(os.getpgid(handle_1.pid), signal.SIGKILL)

    elif program_type == "mininet":
        try:
            handle_2 = subprocess.Popen(program_command, start_new_session=True, stdout=subprocess.PIPE)
            output = handle_2.stdout.read()
            rc = handle_2.wait(timeout=wait_time)   # at this point, if process is killed, the thread exits
            print("MININET PROGRAM {0}", rc)
        except subprocess.TimeoutExpired:
            print("Timeout for tcpdump, terminating ...")
            os.killpg(os.getpgid(handle_2.pid), signal.SIGKILL)

    return

def main(algos=[""], num_entries=["3"]):

    # wait_time = 30
    wait_time = 300
   
    for algo in algos:
        for entries in num_entries:

            clear_mn = subprocess.run(["sudo", "mn", "-c"])

            print(clear_mn.stdout)

            time.sleep(1)
        
            program_command = ["sudo", "ryu", "run" ,"--verbose", "mininet/simple_controller.py"]
            program_type = "controller"
            p1 = threading.Thread(target=run_process, args=(program_command, program_type, wait_time,))

            # TODO: here create the file that will be used to record the timestamp from the publisher and receiver in a CSV format for each message.
            
            program_command = ["sudo", "python", "mininet/mininet_setup.py", algo, entries]
            program_type = "mininet"
            p2 = threading.Thread(target=run_process, args=(program_command, program_type, wait_time, ))
            
            p1.start()
            time.sleep(1)
            p2.start()
            p1.join(wait_time)
            p2.join(wait_time)

            if handle_1:
                # print("handle_1 here terminated")
                handle_1.terminate()
                # os.kill(handle_1.pid, signal.SIGTERM)
                print("handle_1 here terminated")
                os.killpg(os.getpgid(handle_1.pid), signal.SIGKILL)

            
            if handle_2:
                handle_2.terminate()
                print("handle_2 here terminated")
                # os.killpg(os.getpgid(handle_2.pid), signal.SIGKILL)
            
            time.sleep(1)
    return


if __name__ == '__main__':
    
    # algos = ["none", "hmac", "gmac", "blake2b", "blake2s", "ascon"]
    # algos = ["ascon"]
    # algos = ["blake2b", "blake2s"]
    algos = ["blake2b"]

    # String as number since the GOOSE program will convert it to integer.
    # num_entries = ["3", "4", "5", "6"]
    num_entries = ["6"]
    # num_entries = ["3"]

    
    main(algos=algos, num_entries=num_entries)