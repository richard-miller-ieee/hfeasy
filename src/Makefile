include ../Makefile.mk

OBJECTDIR=../projects/build_lpxx30

USERAPP_SRC = \
app_main.c \
uart.c \
modbus.c \
config.c gpio.c  network.c  \
httpd.c  led.c

APPCFLAGS = -D__LPXX30__

USERAPP_OBJS=${addprefix $(OBJECTDIR)/,$(USERAPP_SRC:.c=.o) $(USERAPP_SRC:.c=.o)}

.PHONY: force

all:
	@mkdir -p $(OBJECTDIR)
	make userapps.a

userapps.a: $(USERAPP_OBJS)
	echo "$(AR) $(AROPTS) $@ $^"
	$(AR) $(AROPTS) $@ $^

print:
	echo "USERAPP_SRC=$(USERAPP_SRC)"
	echo "USERAPP_OBJS=$(USERAPP_OBJS)"

$(OBJECTDIR)/build_git.h: force | $(OBJECTDIR)
	@set -e; \
	origin=$$(git -C .. remote get-url origin 2>/dev/null) || { \
		echo "warning: Git origin unavailable" >&2; origin=unavailable; \
	}; \
	origin=$$(printf '%s' "$$origin" | sed -E 's#^([a-zA-Z][a-zA-Z0-9+.-]*://)[^/@]*@#\1#; s/[?#].*//'); \
	if [ $${#origin} -gt 256 ] || ! printf '%s\n' "$$origin" | grep -Eq '^[a-zA-Z0-9._~%:/@+-]+$$'; then \
		echo "error: Git origin cannot be safely embedded in the footer" >&2; exit 1; \
	fi; \
	commit=$$(git -C .. rev-parse --short=12 HEAD 2>/dev/null) || { \
		echo "warning: Git commit unavailable" >&2; commit=unavailable; \
	}; \
	{ printf '#define HFEASY_GIT_ORIGIN "%s"\n' "$$origin"; \
	  printf '#define HFEASY_GIT_COMMIT "%s"\n' "$$commit"; } > "$@.tmp"; \
	if ! cmp -s "$@.tmp" "$@"; then mv "$@.tmp" "$@"; else rm "$@.tmp"; fi

$(OBJECTDIR)/config.o: $(OBJECTDIR)/build_git.h
$(OBJECTDIR)/config.o: APPCFLAGS += -I$(OBJECTDIR)

$(OBJECTDIR)/%.o: %.c | $(OBJECTDIR)
	@echo "-----------------make target:$@ $(makefn3)-----------------"
	$(CC) $(CFLAGS) $(APPCFLAGS) -c $< -o $@

clean:
#	/bin/rm -f *.o *.elf *.a *.bin *.asm 
	/bin/rm -rf $(OBJECTDIR)

