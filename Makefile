CFLAGS = -O2 -Wall -Wno-deprecated-declarations
PREFIX = /Library/Printers/KonicaMinolta/bizhub206
PPDDIR = /Library/Printers/PPDs/Contents/Resources

bizhub-gdi: bizhub-gdi.c vendor/jbigkit/jbig.c vendor/jbigkit/jbig_ar.c
	$(CC) $(CFLAGS) -o $@ $^ -lcups -lcupsimage

install: bizhub-gdi
	install -d -o root -g wheel -m 755 $(PREFIX)
	install -o root -g wheel -m 755 bizhub-gdi $(PREFIX)/bizhub-gdi
	install -o root -g wheel -m 644 bizhub206-gdi.ppd $(PPDDIR)/bizhub206-gdi.ppd

uninstall:
	rm -f $(PREFIX)/bizhub-gdi $(PPDDIR)/bizhub206-gdi.ppd
	rmdir $(PREFIX) 2>/dev/null || true
	rmdir /Library/Printers/KonicaMinolta 2>/dev/null || true

clean:
	rm -f bizhub-gdi

.PHONY: install uninstall clean
