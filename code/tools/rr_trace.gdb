# Start "make debug" with the priority image before running this script.
set pagination off
set confirm off
set architecture riscv:rv64
target remote localhost:1234
thbreak do_wait if current->pid == 2
continue
set $samples = 0
hbreak RR_proc_tick
commands
  silent
  printf "tick=%lu pid=%d remaining_before=%d waiting=%u\n", ticks, current->pid, current->time_slice, rq->proc_num
  set $samples = $samples + 1
  if $samples == 30
    detach
    quit
  end
  continue
end
continue
