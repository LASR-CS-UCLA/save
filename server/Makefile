SOBJS=server.o

IPOBJS=../mon/rtm_map.o

MONOBJS=../mon/fwtable_monitor.o ../mon/qmon.o

TOBJS=../structures/ftable.o ../structures/itable.o

ALLOBJS = $(SOBJS) $(MONOBJS)

all: server 

server: $(SOBJS) $(MONOBJS) $(IPOBJS) $(TOBJS) $(LIBTHREAD) $(LIBIPQ) $(LIBUTILS)

clean: 
	rm -f $(SOBJS) $(MONOBJS) $(IPOBJS) $(TOBJS) server





