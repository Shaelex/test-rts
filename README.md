# RTS 2.5D w Unreal Engine 5.8

Prototyp współczesnego RTS-a na Windows. Edytor otwiera mapę `Content/Maps/RTS_District.umap` z dziesięcioma niszczalnymi budynkami i trzema zaparkowanymi pojazdami. W trybie **Play** sterujesz ortograficzną kamerą nad światem 3D i jednym żołnierzem oznaczonym zielonym wskaźnikiem.

Jeśli edytor jest już otwarty na innej mapie, wybierz **Maps → RTS_District** w Content Browserze i uruchom **Play**. Do szybkiego porównania destrukcji możesz otworzyć mniejszą mapę **RTS_City**.

| Sterowanie | Działanie |
|---|---|
| WASD lub strzałki | Przesuwanie kamery względem kadru |
| Q / E (przytrzymaj) | Obrót wokół środka kadru przy stałym nachyleniu |
| Kółko myszy | Przybliżanie i oddalanie |
| Lewy przycisk myszy na mapie | Rzut granatem we wskazane miejsce |
| Prawy przycisk myszy na podłożu | Rozkaz ruchu dla żołnierza |

## Uruchomienie i weryfikacja

Wymagania obejmują UE 5.8 oraz obsługiwany przez Unreal zestaw MSVC i Windows SDK na Windows. Uruchom poniższe polecenie z katalogu projektu. Po udanej kompilacji do ręcznego sprawdzenia otwórz `Test.uproject` i wybierz **Play**.

```powershell
./Scripts/Verify-RTS.ps1
```

W razie niestandardowej instalacji podaj `-EngineRoot 'D:\Epic Games\UE_5.8'` lub ustaw `UE_ENGINE_ROOT`. Opcja `-Stage Build` buduje edytor. Opcja `-Stage Test` uruchamia testy `Project.RTS.*` na zbudowanym module. Raport i logi każdego uruchomienia trafiają do `Saved/Verification/`.

W Play in Editor kliknij prawym przyciskiem po drugiej stronie budynku. Żołnierz ma obejść przeszkodę. Kliknięcie dachu podczas marszu ma pozostawić poprzedni rozkaz w mocy. Ten scenariusz i zachowanie kamery są objęte testami automatycznymi.

Podejdź do otworu drzwiowego i kliknij prawym przyciskiem podłogę wewnątrz. Dach, elewacja i strop powyżej żołnierza stają się półprzezroczyste. W obu kamienicach i biurach żołnierz może wejść po schodach na wyższą kondygnację. Po wyjściu budynek odzyskuje pełną widoczność.

Kliknij lewym przyciskiem w ścianę albo w podłoże blisko niej. Wybuch odrywa cegły wokół trafienia. Po utracie podparcia mur nad wyłomem osuwa się. Trafienie w dach otwiera wyrwę w miejscu uderzenia. Gdy ubywa podpór, kolejne płyty przechylają się i spadają. Okna i drzwi są otworami w murze. Ściany i sekcje dachu są tworzone po uruchomieniu **Play**.

Na `RTS_District` granat ma testową siłę **×10** i około **3,16×** większy promień. Cegły i płyty startują zgodnie z wektorem od miejsca wybuchu do fragmentu. Ten sam wybuch nadaje kierunek fragmentom, które ściana uwolni w kolejnych klatkach. Na mniejszej mapie `RTS_City` można sprawdzić standardowy granat.

Wybuch wyrzuca jasny pył przy powierzchni i ciemniejszy dym nad wyrwą. Na otwartej ulicy fala rozchodzi się po okręgu. Mur zatrzymuje jej bezpośredni front. Słabszy impuls może dotrzeć przez otwór lub ominąć krawędź przeszkody. Betonowe płyty kruszą się miejscowo przy słabszych trafieniach. Twarde lądowanie zostawia kilka większych brył. Silniejszy wybuch rozłupuje płytę na więcej drobnych kawałków. Osiadłe cegły i beton mogą ponownie się poruszyć po uderzeniu lub wybuchu. Cegły i płyty wzbijają przy uderzeniu dodatkowy pył, który utrzymuje się około 1,6–2,6 s.

Rzuć granat w zaparkowany pojazd lub tuż obok niego. Obrażenia są większe bliżej wybuchu. Pasek nad pojazdem pokazuje pozostały stan, a po jego wyczerpaniu zostaje wrak.

Zasady działania i pomiar destrukcji są opisane w [planie prototypu](Docs/Prototype.md#destrukcja-i-wydajność).

## Następne zadanie

Zacznij od pierwszego grywalnego wycinka w [planie prototypu](Docs/Prototype.md). Zasady pracy kolejnych agentów zawiera [AGENTS.md](AGENTS.md).
