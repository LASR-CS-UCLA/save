IPOBJ=rtm_map.o ipneigh.o

FWTMONOBJ=fwtable_monitor.o

ALLOBJ=$(FWTMONOBJ) 

all: fwtable_monitor ip

ip: $(IPOBJ) $(LIBNETLINK) $(LIBUTILS)

fwtable_monitor: $(FWTMONOBJ) $(LIBNETLINK) $(IPOBJ) $(LIBUTILS)

clean:
	rm -f $(FWTMONOBJ) $(IPOBJ) fwtable_monitor ip
