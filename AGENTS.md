# Praca nad RTS 2.5D

Przeczytaj [README](README.md) i [plan prototypu](Docs/Prototype.md). Pracuj nad jednym zachowaniem gracza naraz. Przed edycją sprawdź stan katalogu roboczego i uwzględnij rozpoczęte zmiany.

- Pisz reguły gry, obsługę rozkazów i granice między systemami w C++. Używaj Blueprintów i Data Assets do strojenia parametrów, wyglądu i kompozycji poziomu po pojawieniu się takiej potrzeby.
- Oddziel wejście gracza, sterowanie kamerą, prezentację i wykonanie rozkazów. Kontroler przekazuje intencję gracza. Walidacja celu i wykonanie rozkazu należą do logiki gry.
- Stosuj konwencje Unreal. Trzymaj rozgrywkę na płaszczyźnie XY i używaj osi Z do wysokości. Przy zadaniach zależnych od kamery przelicz ekran na świat przez API Unreal.
- Zgłaszaj w opisie zmiany nowe mapy, Blueprinty i inne pliki binarne. Zmieniaj je narzędziami Unreal. Skrypty używane do odtwarzania fixture testowego trzymaj w projekcie.
- Uruchom `./Scripts/Verify-RTS.ps1` po zmianie runtime. Dodawaj testy zachowania pod prefiksem `Project.RTS.`, gdy istniejące testy nie łapią konkretnej regresji. Przy zmianie sterowania, kamery lub grafiki wykonaj też ręczny smoke test w Play in Editor.
- W podsumowaniu wymień zmienione zachowanie, faktycznie przeprowadzone testy i otwarte blokery. Przy błędzie narzędzi podaj ścieżkę do logu i pierwszą istotną przyczynę.
