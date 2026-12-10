# Plan prototypu RTS 2.5D

## Ustalenia startowe

- Współczesny wojenny RTS dla jednego gracza na Windows, klawiatura i mysz. Plansza i kolizje w 3D, rozgrywka przede wszystkim na XY. Kamera ortograficzna patrzy z góry pod stałym nachyleniem i obraca się wokół środka kadru.
- Minimalna pętla prototypu to zaznaczyć jednostki, wysłać je w wybrany punkt i zobaczyć, czy dotarły lub dlaczego rozkaz się nie powiódł.

## Kod i punkty wejścia

| Element | Odpowiedzialność |
|---|---|
| `ARTSGameMode` | Przypisanie kontrolera i kamery, utworzenie żołnierzy, drużyn i pojazdów przy znacznikach startowych |
| `ARTSPlayerController` | Sterowanie kamerą, zaznaczanie kliknięciem i prostokątem, przekazanie rozkazu ruchu lub ataku |
| `ARTSCameraPawn` | Projekcja, ruch po XY, obrót wokół środka kadru i limit zoomu |
| `ARTSSoldier` | Ruch po NavMesh, rzut granatem, drużyna, 3 punkty życia, wybór celu i ogień z karabinu |
| `ARTSBullet` | Pocisk lecący po prostej. Zatrzymuje się na przeszkodzie albo zabiera punkt życia pierwszemu wrogowi na torze |
| `RTSSquad` | Wspólne zasady drużyny: szyk przy rozkazie ruchu i miejsca za zasłonami |
| `ARTSSquadAI` | Dowodzenie drużyną komputera: marsz na wroga, krycie się po kontakcie, skoki od zasłony do zasłony |
| `ARTSHUD` | Punkty życia nad żołnierzami, prostokąt zaznaczenia, stan i wynik starcia |
| `ARTSGrenade` | Łuk lotu, zderzenie z otoczeniem i efekt wybuchu |
| `ARTSMasonryBuilding` | Instancje cegieł, sekcje kolizji ścian i detale elewacji |
| `ARTSDestructionManager` | Kolejkowanie wybuchów, ubytki muru i wspólna pula fizyki Chaos |
| `ARTSDestructionEffects` | Dwie pule cząsteczek pyłu i dymu oraz ograniczenie nakładających się obłoków |
| `ARTSShockwave` | Rozchodzenie się fali, osłona pojazdów i impuls przekazywany gruzowi |
| `ARTSParkedVehicle` | Stan pojazdu, obrażenia od wybuchu i wygląd wraku |
| `/Game/Maps/RTS_District` | Domyślna mapa z dziesięcioma budynkami, trzema pojazdami i większym zakresem kamery |
| `/Game/Maps/RTS_City` | Mała mapa testowa z dwoma budynkami |
| `/Game/Maps/SQUAD_3VS4` | Miasto z parkiem, 36 budynków, wraki i zasłony. Trzech strzelców gracza przeciw trzem strzelcom komputera |
| `Project.RTS.Foundation.*` | Sprawdzenie konfiguracji oraz zachowania kamery |
| `Project.RTS.City.Movement` | Sprawdzenie trasy wokół budynku i zachowania rozkazu po kliknięciu dachu w Play in Editor |
| `Project.RTS.City.Grenade` | Sprawdzenie rzutu z pozycji żołnierza, łuku lotu i eksplozji na mapie w Play in Editor |
| `Project.RTS.City.Destruction` | Sprawdzenie lokalnego otworu w dachu, pozostających podpór, opadania płyt i serii 96 żądań |
| `Project.RTS.District.Vehicles` | Sprawdzenie rozmiaru dzielnicy, trafienia, obrażeń obszarowych i stanu wraku |
| `Project.RTS.Foundation.RifleRules` | Sprawdzenie drużyn, trafienia pociskiem i trzech punktów życia |
| `Project.RTS.Foundation.CoverSpots` | Sprawdzenie miejsc za zasłoną względem kierunku zagrożenia |
| `Project.RTS.Squad.Battle` | Sprawdzenie składu drużyn, zaznaczania, rozkazów, pocisku na przeszkodzie i natarcia przeciwnika w Play in Editor |

Skrypt `Scripts/Create-RTSCityMap.py` odtwarza mapę i jej materiały w projekcie UE 5.8 z włączonym Python Editor Script Plugin. Powierzchnie przyjmujące rozkazy ruchu mają tag `RTSMoveSurface`. Punkt startu jednostki to Target Point z tagiem `RTSSoldierStart`.

Skrypt `Scripts/Create-RTSDistrictMap.py` tworzy większą mapę przy użyciu tych samych materiałów i reguł destrukcji. Znacznik `RTSCameraBounds` na podłożu rozszerza przesuwanie i zoom. Znaczniki `RTSVehicleStart` dodają nieruchome pojazdy. Wybuch rozlicza ich stan bezpośrednio, niezależnie od kolejki destrukcji murów.

Skrypt `Scripts/Create-RTSSquadMap.py` tworzy mapę `SQUAD_3VS4` i materiał `M_Sandbag`. Uruchomiony zwykłym `python3` tylko sprawdza układ mapy i może zapisać jej szkic SVG. Znaczniki `RTSSquadPL` i `RTSSquadRU` stawiają strzelców obu drużyn. Znacznik `RTSVehicleStart` z dodatkowym tagiem `RTSVehicleWreck` albo `RTSVehicleDamaged` stawia wrak lub uszkodzony pojazd. Zasłoną dla drużyny komputera jest każdy aktor z tagiem `RTSCover`, czyli ściany z worków, zapory betonowe i wszystkie pojazdy.

Skrypt `Scripts/Create-RTSGrenadeMaterial.py` odtwarza materiał `M_GrenadeGlow` używany podczas lotu i eksplozji.
Skrypt `Scripts/Create-RTSDestructionFX.py` odtwarza teksturę i materiał obłoków w `/Game/Art/Destruction`.
Widoczny front fali korzysta z instancji tego samego materiału pyłu co obłoki.

## Wygląd miasta

`RTS_District` i `RTS_City` używają map koloru, normalnych i szorstkości. Asfalt, betonowe płyty chodnika i podłoże są mapowane w jednostkach świata. Cegły i piaskowiec pobierają próbki z powierzchni poszczególnych bloków. Niebieskie światło otoczenia pochodzi z fotografii HDR, a osobne światło kierunkowe daje miękkie cienie. Krawężniki, latarnie i pokrywy studzienek są detalami bez kolizji.

`Scripts/Apply-RTSCityLook.py` importuje materiały i dopisuje detale na istniejących mapach. Do uruchomienia z Python Editor Script Plugin ustaw `RTS_CITY_LOOK_SOURCES` na katalog ze źródłami nazwanymi `<slug>_Color.*`, `<slug>_Normal.*` i `<slug>_ARM.*` oraz plikiem nieba `T_CityDaylight.hdr`. Mapy powierzchni mają rozdzielczość 1K, zdjęcia cegły i kamienia 2K, a niebo 1K. Skompilowane zasoby Unreal są w `Content/Art/CityPrototype`.

Źródła CC0 dla ulicy i dachu. [Road Damaged](https://polyhaven.com/a/road_damaged) · [Square Concrete Pavers](https://polyhaven.com/a/square_concrete_pavers) · [Worn Asphalt](https://polyhaven.com/a/worn_asphalt)

Źródła CC0 dla murów, betonu i nieba. [Red Brick](https://polyhaven.com/a/red_brick) · [Old Sandstone 02](https://polyhaven.com/a/old_sandstone_02) · [Concrete Floor 01](https://polyhaven.com/a/concrete_floor_01) · [Kloofendal 48d Partly Cloudy (Pure Sky)](https://polyhaven.com/a/kloofendal_48d_partly_cloudy_puresky)

## Destrukcja i wydajność

Po uruchomieniu gry oznaczone bryły budynków zastępują cztery ceglane ściany. Na mapie testowej `RTS_City` dwa budynki składają się z około 1650 renderowanych cegieł. Przy każdym budynku instancje korzystają ze wspólnej siatki. Pełna sekcja muru ma jedną bryłę kolizji. Otwory okienne i drzwiowe wycinają cegły oraz bryły kolizji na całej grubości muru. Drzwi mają prześwit co najmniej 110 × 210 cm. Gdy wybuch odrywa wybrane cegły, kolizję uszkodzonej sekcji przejmują odcinki zachowanych rzędów. Większa dzielnica współdzieli ten sam budżet aktywnych odłamków i dachów.

### Sekcje dachów

Kamienice mają pokrycie z papy, biura jasną membranę, a warsztaty nachyloną połać z blachy trapezowej. Każdy dach składa się z sekcji z osobną kolizją, a współrzędne pokrycia są ciągłe w całej połaci. Rozdzielanie sekcji zachowuje ich położenie w oryginalnym wzorze. Attyki, obróbki, odpływy i wyposażenie opadają z sekcjami, do których są przyczepione. `Scripts/Apply-RTSRoofs.py` odtwarza materiały i oznacza stare nadbudówki do zastąpienia.

Trafienie może odłupać krawędź sekcji albo ją uwolnić. Mocne lądowanie dzieli płytę na trzy do pięciu większych brył. Liczba kawałków rośnie z siłą uderzenia do dziesięciu. W betonowej płycie widać przekrój warstw, a rozdzielone panele metalowe mają pogięte brzegi. Każdy większy kawałek ma własną uproszczoną kolizję. Lekkie odłamki korzystają z instancji animowanych bez fizyki.

Każda krawędź dachu sprawdza ciągłość odpowiadających jej odcinków muru. Płyta trzyma się bezpośrednio na ścianie albo dzięki ciągłemu połączeniu przez maksymalnie dwie sąsiednie płyty. Gdy odcinek muru traci ciągłość cegieł, sekcje nad wyrwą kolejno odpadają. Prędkość początkowa cegły lub płyty wynika z położenia fragmentu względem miejsca wybuchu, także przy późniejszej utracie podparcia. Dodatkowe odłamki animujemy bez kolizji. Dalsze płyty pozostają na górze tam, gdzie nadal mają podparcie.

Płyty odrywają się w klatce, w której tracą podparcie. Gdy pula Chaos jest pełna, dalsze płyty od razu opadają z grawitacją i wykrywają podłoże testem kolizji. Po uzyskaniu wolnego miejsca zachowują położenie, orientację i prędkość, a pierwszeństwo mają płyty, które dotarły do powierzchni. Tarcie, mała sprężystość i tłumienie obrotu ograniczają odbicia. Płyta zachowuje ułożenie z symulacji po wyhamowaniu na potwierdzonej podporze. Osiadła płyta może podeprzeć kolejną. Usunięcie podparcia wznawia symulację. [Ustawienia wydajności Chaos](https://dev.epicgames.com/community/learning/tutorials/KWeX/unreal-engine-a-tech-artist-s-playbook-for-chaos-performance) · [Podparcie i usypianie fragmentów w UE 5.8](https://dev.epicgames.com/documentation/unreal-engine/physics-field-reference-guide-in-unreal-engine)

Wybuch tworzy gęsty, jasny pył i wolniej unoszący się ciemny dym. Pierwsze mocne uderzenia cegieł i płyt dodają obłoki kontaktowe. Pył utrzymuje się około 1,6–2,6 s, a dym około 2,2–3,4 s. Oba efekty korzystają z dwóch instancjonowanych siatek i wspólnego materiału z miękkimi krawędziami, bez własnych kolizji. Limit obłoków kontaktowych i krótkie grupowanie w komórkach przestrzennych ograniczają nakładanie się pyłu przy większym zawaleniu. [Przenikanie miękkich efektów przez geometrię](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/UMaterialExpressionDepthFade?application_version=5.8)

Na otwartej przestrzeni front rośnie przez 0,48 s. Kolizja muru zatrzymuje bezpośrednią falę. Droga wokół krawędzi lub przez świeżo otwartą wyrwę opóźnia i osłabia impuls. Widoczny front składa się z 64 próbek kierunku. Pojazdy oceniają osłonę kilku punktów swojej bryły, a poruszające się cegły i płyty przyjmują impuls w kierunku, z którego dotarła fala. Sekcje budynku są rozpatrywane po dojściu frontu z osobnym limitem 48 zapytań o drogę na klatkę. Promień wyłomu wyznacza osobno odległość każdej cegły od środka wybuchu.

Odłamki korzystają z fizyki Chaos. Osiadłe cegły i beton zachowują uśpione ciała, które może obudzić kolejny wybuch lub zderzenie z betonowym gruzem. Cegły mają kolizję z otoczeniem i gruzem dachu. Cegły nie zderzają się ze sobą, a gruz nie przebudowuje NavMesh. Wizualna drobnica jest animowana bez kolizji. Renderowanie ścian odświeża się raz na budynek w klatce.

| Budżet | Limit w prototypie |
|---|---:|
| Wybuchy w kolejce | 64 |
| Wybuchy obsłużone w klatce | 4 |
| Sekcje muru objęte jednym wybuchem ×1 / ×10 | do 3 / sekcje z cegłami w promieniu wyłomu |
| Sekcje usunięte w klatce, w tym przez zawalenie | 12, w tym do 6 z zawalenia |
| Nowe cegły z fizyką na wybuch / klatkę | 16 / 24 |
| Aktywne cegły z fizyką w całym świecie | 256 |
| Aktywne cegły animowane bez kolizji | do 128 w świecie, do 48 nowych w klatce |
| Aktywne płyty dachowe / fragmenty dachu | 12 / 24 ciała Chaos |
| Aktywne cząstki efektów | 156 pyłu i 56 dymu |
| Obłoki z uderzeń w klatce | 6 |
| Płyty rozłupywane w klatce | 2 |
| Osiadłe cegły z uśpioną fizyką | 384 |
| Granaty i ich efekty w toku na żołnierza | 12 |

Przy chwilowym nasyceniu puli ściana nadal przyjmuje rozpatrzone uszkodzenia, a eksplozja pokazuje mniej odłamków. Jeśli pełna jest kolejka, kolejne eksplozje zachowują błysk, a uszkodzenia muru z tych zdarzeń są pomijane. Gdy stan zniszczeń stanie się kluczowy dla rozgrywki, utrwalaj rozkazy uszkodzeń w logice gry i ograniczaj osobno koszt prezentacji.

Tag `RTSGrenadeStress` na punkcie startowym żołnierza ustawia granat na ×10. Obrażenia pojazdów skalują się liniowo, promień rośnie o pierwiastek z mnożnika, a mocniejsza eksplozja obejmuje więcej cegieł i płyt. Praca nad jednym wybuchem może zostać wznowiona w następnej klatce, żeby dotrzymać budżetu zmian kolizji i aktywnych odłamków.

Dla ważnych budynków, które mają się zawalać pod własnym ciężarem, można użyć osobno przygotowanych, zakotwiczonych Geometry Collections. Klastry i limity zwalniania fragmentów w Chaos pozwalają kontrolować liczbę aktywnych ciał. W masowej zabudowie obecne sekcje dają przewidywalną liczbę zmian kolizji i koszt symulacji. [Klastrowanie w UE 5.8](https://dev.epicgames.com/documentation/unreal-engine/cluster-geometry-collections-user-guide-in-unreal-engine) · [Limity solvera Chaos](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Chaos/FChaosSolverDestructionSettings?application_version=5.8)

### Pomiar

```powershell
./Scripts/Verify-RTS.ps1 -ProfileDestruction
```

Polecenie uruchamia test serii wybuchów z renderowaniem poza ekranem. Raport zapisuje liczbę żądań, otworów, aktywnych i osiadłych cegieł. Plik `Destruction.utrace` można otworzyć w Unreal Insights. Zaznacz zakres między zakładkami `RTS masonry burst queued` i `RTS masonry burst drained`. Porównaj czas klatek, `RTS_DestructionTick`, `RTS_BreakWallPanels`, zadania Chaos i generowanie nawigacji. Przed podnoszeniem limitów porównaj taki sam scenariusz na docelowym sprzęcie, w widoku z nieruchomą kamerą i przy ruchu kamery. [Kanały śladu w UE 5.8](https://dev.epicgames.com/documentation/unreal-engine/unreal-insights-reference-in-unreal-engine-5?lang=en-US)

Pomiar bazowy z D3D12 wykonano przed dodaniem zawalania dachów. Test zgłosił 96 wybuchów w jednej klatce. Kolejka przyjęła 64, które wybiły 60 sekcji. Szczyt wyniósł 64 aktywne cegły, a po zakończeniu symulacji zostało 61 osiadłych instancji. Unreal Insights zmierzył średnio **0,045 ms** i maksymalnie **1,75 ms** dla `RTS_DestructionTick` na wątku gry. To czas kodu obsługi destrukcji w tym przebiegu. Czas solvera, nawigacji, renderowania i całej klatki należy mierzyć na ich osobnych ścieżkach.

Test z sekcjami dachu uruchomiono bez renderowania. Z 96 żądań kolejka przyjęła 64. Ubyły 62 sekcje muru, spadło 11 płyt, a szczyt symulacji wyniósł 64 aktywne cegły i 4 aktywne płyty w Chaos. Po bezpośrednim trafieniu test sprawdził też otwartą kolizję wyłomu i nienaruszoną sąsiednią płytę.

## Kolejność zadań

Zrobione na mapie `SQUAD_3VS4`: zaznaczanie kliknięciem i prostokątem, rozkaz grupowy z osobnymi miejscami w szyku, ogień z karabinu i prosty przeciwnik. Granat przeszedł z LPM na klawisz G.

1. **Walka drużyn do dopracowania.** Żołnierze nie mają animacji, granat nie rani żołnierzy, a przeciwnik nie wchodzi do budynków i nie okrąża. Sprawdź w grze, czy drużyny nie blokują się w przejściach.
2. **Pierwszy cel rozgrywki.** Dodaj prostą misję zajęcia punktu, warunek ukończenia i restart. Sprawdź cały przebieg od uruchomienia mapy do ponownego podejścia.

Każdy krok ma kończyć się scenariuszem, który można samodzielnie odtworzyć z bieżącego stanu projektu.
