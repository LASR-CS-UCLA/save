SOBJS=save.o ../server/server.o

IPOBJS=../interfaces/rtm_map.o

MONOBJS=../interfaces/fwtable_monitor.o ../interfaces/qmon.o ../interfaces/interfaces.o 

TOBJS=../structures/ftable.o ../structures/itable.o ../structures/itree.o \
	../structures/btree.o ../structures/address.o ../structures/sas.o ../structures/save_update.o

ALLOBJS = $(SOBJS) $(MONOBJS)

all: save

save: $(SOBJS) $(MONOBJS) $(IPOBJS) $(TOBJS) $(LIBTHREAD) $(LIBIPQ) $(LIBUTILS)

clean: 
	rm -f $(SOBJS) $(MONOBJS) $(IPOBJS) $(TOBJS) save core





