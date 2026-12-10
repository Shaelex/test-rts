# Modele piechoty RTS

| Siatka | Sylwetka |
| --- | --- |
| `SM_Infantry_Rifleman` | Strzelec z karabinem i małym plecakiem |
| `SM_Infantry_Sniper` | Snajper z dłuższym karabinem, optyką i osłoną ramion |
| `SM_Infantry_Medic` | Medyk z jasną apteczką i oznaczeniem na plecaku |
| `SM_Infantry_Supply` | Jednostka zaopatrzenia ze skrzynią i dużym plecakiem |

[Plansza z widokami modeli](Podglad.jpg) pokazuje każdą rolę w trzech stylizowanych paletach. Polska ma barwy oliwkowe, Rosja szarozielone, a Chiny piaskowo-brązowe. Wszystkie korzystają z jednego wzoru kamuflażu.

## Zmiana munduru w Unreal Editorze

Siatki są w **Content Browser → Art → Infantry**. Każda ma około 185 cm wysokości, punkt obrotu przy stopach i przód skierowany wzdłuż osi +X. To statyczne modele w gotowych pozach.

1. Przeciągnij siatkę na poziom i otwórz **Details → Materials**.
2. Przypisz `MI_PL_Uniform` i `MI_PL_Equipment`, `MI_RU_Uniform` i `MI_RU_Equipment` albo `MI_CN_Uniform` i `MI_CN_Equipment`. Slot `Details` nadaje stałe kolory akcesoriom, butom i twarzy.
3. Aby dodać własną paletę, zduplikuj parę instancji w **Art → Infantry → Materials**. Zmień `Tint` osobno dla munduru i oporządzenia. Mundur ma też parametry `CamoStrength` i `CamoPattern`.

W przyszłości wybór kraju może przypisywać dwie instancje materiałów do tych samych nazw slotów na każdej roli.

## Źródła i podgląd w grze

- Pliki `.glb` zawierają geometrię, UV, kolory wierzchołków i polską paletę startową. Można je importować do Blendera. `Camo.png` i `Palettes.json` zawierają źródłowy kamuflaż oraz definicje palet.
- `python Scripts/Create-RTSInfantry.py` odtwarza źródła z użyciem Pillow. `Scripts/Import-RTSInfantry.py` tworzy brakujące assety Unreal i stosuje palety z JSON. Uruchom go w edytorze z Python Editor Script Plugin lub przez commandlet `-run=pythonscript -script="<pełna ścieżka>"`.
- Aby obejrzeć wszystkie warianty z kamery gry, otwórz `RTS_City` i uruchom `Scripts/Stage-RTSInfantryPreview.py` przez Python Editor Script Plugin. Wybierz **Play** i przybliż środek ulicy. Po zakończeniu **Undo** usuwa ustawienie poglądowe z otwartego poziomu.
