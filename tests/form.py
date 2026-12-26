# Schreibt eine kleine PDF mit Text, Textfeld, Haekchen, Auswahl und zwei runden Knoepfen. Aufruf: form.py ziel.pdf [en|de]; mit Sprache als Mitgliedsantrag fuer Bildschirmfotos
import sys
objs = ["<</Type/Catalog/Pages 2 0 R/AcroForm<</Fields[6 0 R 7 0 R 8 0 R 13 0 R]/DR<</Font<</Helv 5 0 R>>>>/DA(/Helv 12 Tf 0 g)/NeedAppearances true>>>>",
 "<</Type/Pages/Kids[3 0 R 9 0 R]/Count 2>>", "<</Type/Page/Parent 2 0 R/MediaBox[0 0 400 500]/Contents 4 0 R/Resources<</Font<</F1 5 0 R>>>>/Annots[6 0 R 7 0 R 8 0 R 14 0 R 15 0 R]>>",
 None, "<</Type/Font/Subtype/Type1/BaseFont/Helvetica/Encoding/WinAnsiEncoding>>",
 "<</Type/Annot/Subtype/Widget/FT/Tx/T(name)/Rect[100 300 300 324]/F 4/DA(/Helv 12 Tf 0 g)/MK<</BC[0.6]>>/P 3 0 R>>",
 "<</Type/Annot/Subtype/Widget/FT/Btn/T(ok)/Rect[100 260 116 276]/F 4/MK<</BC[0.6]/CA(4)>>/AS/Off/V/Off/AP<</N<</Yes 10 0 R/Off 11 0 R>>>>/P 3 0 R>>",
 "<</Type/Annot/Subtype/Widget/FT/Ch/Ff 131072/T(land)/Opt[(Berlin)(Wien)(Bern)]/V(Berlin)/Rect[100 210 300 234]/F 4/DA(/Helv 12 Tf 0 g)/MK<</BC[0.6]>>/P 3 0 R>>",
 "<</Type/Page/Parent 2 0 R/MediaBox[0 0 400 500]/Contents 12 0 R/Resources<</Font<</F1 5 0 R>>>>>>", None, None, None,
 "<</FT/Btn/Ff 49152/T(farbe)/V/Off/Kids[14 0 R 15 0 R]>>"] + ["<</Type/Annot/Subtype/Widget/Parent 13 0 R/Rect[%d 180 %d 196]/F 4/MK<</BC[0.6]/CA(l)>>/AS/Off/AP<</N<</%s 10 0 R/Off 11 0 R>>>>/P 3 0 R>>" % (x, x + 16, n) for x, n in ((100, "Rot"), (130, "Blau"))]
def stream(s, extra=""): return "<<%s/Length %d>>stream\n%s\nendstream" % (extra, len(s), s)
objs[3] = stream("BT /F1 24 Tf 60 430 Td (Antrag Nummer Sieben) Tj ET BT /F1 12 Tf 60 400 Td (Bitte Name und Ort eintragen.) Tj ET BT /F1 12 Tf 60 308 Td (Name) Tj ET")
objs[9] = stream("0 0 1 rg 2 2 12 12 re f", "/Type/XObject/Subtype/Form/BBox[0 0 16 16]"); objs[10] = stream("", "/Type/XObject/Subtype/Form/BBox[0 0 16 16]")
objs[11] = stream("BT /F1 24 Tf 60 430 Td (Zweite Seite) Tj ET")
if len(sys.argv) > 2: # huebsche Fassung
    de = sys.argv[2] == "de"; t = ("Mitgliedsantrag", "Kletterverein Nordwand", "Name", "Ja, ich will den Rundbrief", "Halle", "Der Beitrag ist am Anfang des Monats f\xe4llig.") if de else ("Membership form", "North Wall Climbing Club", "Name", "Yes, send me the newsletter", "Hall", "The fee is due at the start of the month.")
    at = lambda x, y, s, txt: "BT /F1 %d Tf %d %d Td (%s) Tj ET " % (s, x, y, txt)
    objs[3] = stream("0.055 0.231 0.165 rg 0 452 400 48 re f 1 1 1 rg " + at(40, 470, 20, t[0]) + "0.2 g " + at(40, 420, 13, t[1]) + at(40, 380, 11, t[5]) + at(40, 308, 12, t[2]) + at(126, 264, 11, t[3]) + at(40, 218, 12, t[4]))
    objs[11] = stream("0.2 g " + at(40, 430, 20, "Hallenregeln" if de else "House rules")); objs[2] = objs[2].replace(" 14 0 R 15 0 R", ""); objs[0] = objs[0].replace(" 13 0 R]", "]")
out, pos = b"%PDF-1.5\n", []
for i, o in enumerate(objs, 1): pos.append(len(out)); out += ("%d 0 obj\n%s\nendobj\n" % (i, o)).encode("latin-1")
x = len(out); out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1) + b"".join(b"%010d 00000 n \n" % p for p in pos) + b"trailer<</Size %d/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n" % (len(objs) + 1, x)
open(sys.argv[1], "wb").write(out)
