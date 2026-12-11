# RepoLift

**RepoLift** to graficzny program dla **Arch Linuxa z KDE Plasma 6**, który wysyła foldery z Twojego komputera
na GitHuba: tworzy repozytorium, robi pierwszy commit, synchronizuje zmiany i publikuje wydania (releases).
Pliki trafiają na GitHuba **wyłącznie przez klucz SSH** – żadnych haseł i żadnego tokena w adresie `git remote`.

- Autor: **Kowolik Krzysztof (Z3r[0x30])**
- Wersja: **1.0.0**
- Technologia: C++20, Qt 6 (Widgets), CMake + Ninja
- Interfejs: polski (domyślnie) i angielski – przełączany w locie, bez restartu
- Licencja: MIT (patrz plik `LICENSE`)

---

## 1. Co potrafi program

| Widok | Skrót | Do czego służy |
|---|---|---|
| **Nowy projekt** | `Ctrl+1` | Wybierasz folder i nazwę – RepoLift tworzy repozytorium na GitHubie, dodaje `README.md`, `.gitignore` i `LICENSE` (jeśli chcesz), robi pierwszy commit i wysyła pliki. |
| **Lokalny projekt** | `Ctrl+2` | Folder, który już jest repozytorium git: lista zmian, wybór plików do commita, opis commita, wysyłanie, pobieranie zmian, gałęzie, historia. |
| **Moje repozytoria** | `Ctrl+3` | Lista wszystkich Twoich repozytoriów z GitHuba: szukanie, klonowanie jednym kliknięciem, otwieranie w przeglądarce, publikowanie wydań. |
| **Klucze i Ustawienia** | `Ctrl+4` | Klucze SSH, token GitHub, tożsamość git (imię i e-mail), język, a także zakładka **O autorze / Wsparcie**. |

Dodatkowo:

- **Kontrola przed wysłaniem** (okno **Sprawdź przed wysłaniem**): ostrzeżenie dla plików **powyżej 50 MB**, blokada plików
  **od 100 MB** (GitHub ich nie przyjmie) z propozycją dopisania do `.gitignore` albo przeniesienia do **Git LFS**
  oraz wykrywanie **plików wrażliwych** (`.env`, `*.pem`, `*.key`, `id_rsa` i podobne).
- **Zrozumiałe komunikaty błędów** po polsku, z podpowiedzią i przyciskiem „napraw jednym kliknięciem”.
- **Konsola** (wysuwany panel u dołu okna, `Ctrl+L`): widać w niej każde polecenie `git` / `ssh` i odpowiedzi GitHuba.
  Token ani hasło klucza nigdy się tam nie pojawiają, bo program w ogóle nie podaje ich w poleceniach.
- Wygląd dopasowuje się sam do Twojego motywu KDE (jasny/ciemny Breeze, kolor akcentu) – także gdy zmienisz motyw
  podczas pracy programu.

---

## 2. Wymagania i instalacja zależności (Arch Linux)

Krok 1. Zainstaluj pakiety potrzebne do zbudowania i uruchomienia programu:

```bash
sudo pacman -S --needed qt6-base qt6-svg qt6-tools qtkeychain-qt6 cmake ninja git openssh
```

Krok 2. (Zalecane) Pakiety opcjonalne:

```bash
sudo pacman -S --needed kwallet ksshaskpass git-lfs
```

- `kwallet` – tu program zapisuje Twój token GitHub (zaszyfrowany, nigdy jako zwykły plik),
- `ksshaskpass` – okienko do wpisania hasła klucza SSH, jeśli zabezpieczysz klucz hasłem,
- `git-lfs` – potrzebny tylko wtedy, gdy chcesz wysyłać pliki większe niż 100 MB.

Krok 3. Do zbudowania **pakietu** (`makepkg`) potrzebna jest jeszcze grupa `base-devel`:

```bash
sudo pacman -S --needed base-devel
```

---

## 3. Struktura projektu

```
repolift/
├── CMakeLists.txt              # budowanie (wersja projektu jest tylko tutaj i w PKGBUILD)
├── PKGBUILD                    # lokalny pakiet Arch Linux (buduje z bieżącego folderu)
├── LICENSE                     # licencja MIT
├── README.md                   # ten plik
├── .gitignore
├── data/
│   └── repolift.desktop        # wpis w menu aplikacji KDE
├── resources/
│   ├── icons/
│   │   ├── repolift.svg        # ikona programu (skalowalna)
│   │   └── fallback/           # 29 ikon SVG, używanych gdy motyw ikon ich nie ma
│   └── licenses/
│       ├── GPL-3.0.txt         # szablon licencji do wyboru w „Nowym projekcie”
│       └── Apache-2.0.txt
├── translations/
│   ├── app_pl.ts               # tłumaczenia polskie (kompilowane do .qm i wbudowane w program)
│   └── app_en.ts               # tłumaczenia angielskie
└── source/
    ├── main.cpp                # start programu, wiersz poleceń, wersja
    ├── core/                   # logika bez widoków
    │   ├── AppInfo.hpp         # nazwa, autor, IBAN/BIC, limity rozmiaru plików
    │   ├── AppContext.hpp      # wspólne usługi przekazywane widokom
    │   ├── Async.hpp           # uruchamianie pracy w tle (QtConcurrent)
    │   ├── ProcessRunner.*     # asynchroniczne QProcess (git, ssh, ssh-keygen)
    │   ├── GitService.*        # operacje git: init, commit, push, pull, gałęzie, LFS
    │   ├── GitTypes.hpp        # proste typy danych dla git
    │   ├── GitHubApi.*         # GitHub REST v3 (QNetworkAccessManager)
    │   ├── GitHubUrl.hpp       # rozpoznawanie adresów repozytoriów
    │   ├── SshManager.*        # wykrywanie kluczy, generator Ed25519, test `ssh -T`
    │   ├── AskpassHelper.hpp   # hasło klucza SSH bez zapisu na dysku
    │   ├── TokenStore.*        # token w KDE Wallet (qtkeychain)
    │   ├── ProjectScanner.*    # skan folderu: rozmiary, pliki wrażliwe, typ projektu
    │   ├── Templates.*         # README, .gitignore, LICENSE
    │   ├── Workflow.*          # kolejność kroków „Nowego projektu”
    │   ├── ErrorTranslator.*   # błędy git/ssh/GitHub → zrozumiały polski/angielski opis
    │   ├── FixExecutor.*       # przyciski „napraw jednym kliknięciem”
    │   ├── ActivityLog.*       # dane konsoli
    │   ├── Notifier.hpp        # komunikaty u góry okna i na pasku stanu
    │   ├── LanguageManager.*   # przełączanie PL/EN w locie
    │   ├── ThemeManager.*      # QSS budowany z aktualnej QPalette
    │   ├── Theme.hpp           # pomocnicze kolory motywu
    │   ├── IconProvider.*      # ikony z motywu KDE + zapasowe SVG, kolor dopasowany do motywu
    │   └── Settings.*          # QSettings (okno, ostatni projekt, język, …)
    └── ui/
        ├── MainWindow.*        # okno główne, pasek nawigacji, konsola, skróty
        ├── UiHelpers.*         # małe funkcje pomocnicze widoków
        ├── pages/              # cztery widoki + model listy repozytoriów
        │   ├── NewProjectPage.*
        │   ├── LocalProjectPage.*
        │   ├── RepositoriesPage.*   (+ RepoModel.*)
        │   ├── SettingsPage.*
        │   └── PageBase.hpp
        ├── settings/           # zakładki widoku „Klucze i Ustawienia”
        │   ├── KeysTab.*            # klucze SSH
        │   ├── TokenTab.*           # token GitHub
        │   ├── IdentityTab.*        # imię i e-mail w git
        │   ├── LanguageTab.*        # język i wygląd
        │   └── AboutSupportWidget.* # O autorze / Wsparcie
        ├── dialogs/
        │   ├── PreflightDialog.*    # kontrola plików przed wysłaniem
        │   ├── ReleaseDialog.*      # publikowanie wydań
        │   └── AboutDialog.*
        └── widgets/            # własne kontrolki (przyciski kopiowania, układ zawijany, konsola, …)
```

Katalog z kodem nazywa się `source/`, a nie `src/`, bo `makepkg` sam tworzy katalog `./src` i dwa katalogi o tej
samej nazwie by się gryzły.

---

## 4. Test: budowanie i uruchomienie z folderu projektu

Krok 1. Wejdź do folderu projektu:

```bash
cd ~/repolift
```

Krok 2. Zbuduj program (wersja Release):

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build
```

Krok 3. Uruchom:

```bash
./build/repolift
```

Program możesz też od razu otworzyć na wybranym folderze:

```bash
./build/repolift ~/Projects/moj-program
```

Jeśli w folderze jest już `.git`, otworzy się widok **Lokalny projekt**, w przeciwnym razie – **Nowy projekt**.
To samo działa z menu „Otwórz za pomocą” w menedżerze plików, gdy program jest zainstalowany jako pakiet.

> Uwaga: uruchomiony prosto z `build/` program nie ma jeszcze wpisu `.desktop`, więc Plasma na Waylandzie może
> pokazać ogólną ikonę w pasku zadań. Po instalacji pakietu (punkt 5) ikona jest prawidłowa.

---

## 5. Instalacja jako pakiet Arch Linux

Krok 1. W folderze projektu uruchom:

```bash
makepkg -si
```

`makepkg` zbuduje program z lokalnych plików (nie potrzebuje internetu ani zdalnego repozytorium), utworzy pakiet
`repolift-1.0.0-1-x86_64.pkg.tar.zst` i – dzięki `-i` – od razu go zainstaluje (poprosi o hasło `sudo`).

Krok 2. Znajdź **RepoLift** w menu aplikacji (kategoria Programowanie) albo uruchom w terminalu:

```bash
repolift
```

Pakiet instaluje:

| Plik | Miejsce |
|---|---|
| program | `/usr/bin/repolift` |
| wpis menu | `/usr/share/applications/repolift.desktop` |
| ikona | `/usr/share/icons/hicolor/scalable/apps/repolift.svg` |
| licencja programu (MIT) | `/usr/share/licenses/repolift/LICENSE` |

### Usunięcie programu

```bash
sudo pacman -Rns repolift
```

To usuwa program i jego zależności zainstalowane tylko dla niego. Twoje ustawienia zostają w
`~/.config/Z3r0x30/repolift.conf` – możesz je skasować ręcznie. Token GitHub usuniesz w programie
(**Klucze i Ustawienia → Token GitHub → Usuń token**) albo w menedżerze KDE Wallet (wpis `RepoLift`).

---

## 6. Pierwsze uruchomienie – krok po kroku

### 6.1. Klucz SSH (przesyłanie plików)

1. Otwórz **Klucze i Ustawienia → Klucze SSH** (`Ctrl+4`).
2. Jeśli masz już klucz w `~/.ssh`, program go wykryje i pokaże na liście. Jeśli nie, w sekcji
   **Wygeneruj nowy klucz Ed25519** wpisz komentarz (np. `twoj@komputer`), opcjonalnie **hasło** i kliknij **Generuj klucz**.
3. Zaznacz klucz na liście i kliknij **Użyj tego klucza** (program będzie go stosował do każdej operacji git;
   pozycja **Wybór automatyczny** zostawia wybór samemu `ssh`). Potem kliknij **Kopiuj klucz publiczny** –
   klucz publiczny trafia do schowka, a przycisk na chwilę zmienia podpis na „Skopiowano!”.
4. Kliknij **Otwórz ustawienia kluczy na GitHubie**, wybierz **New SSH key**, wklej klucz i zapisz.
   (Zamiast kroków 3–4 możesz użyć **Dodaj do GitHuba** – ale wtedy token musi mieć uprawnienie `admin:public_key`.)
5. Kliknij **Sprawdź połączenie** – program wykona `ssh -T git@github.com`. Zielona plakietka
   „SSH: połączono jako …” w nagłówku okna (lewy górny róg, obok niej jest przycisk ponownego sprawdzenia)
   oznacza, że wszystko działa.
6. Jeśli klucz ma hasło, kliknij **Dodaj do ssh-agenta** – hasło wpisujesz raz, a program **nigdy nie zapisuje go
   na dysku ani nie podaje w poleceniu**.

### 6.2. Token GitHub (lista repozytoriów i tworzenie repozytoriów)

Token służy tylko do rozmowy z API GitHuba (tworzenie repozytorium, lista repozytoriów, wydania). Same pliki
idą przez SSH.

1. Otwórz **Klucze i Ustawienia → Token GitHub**.
2. Kliknij **Utwórz token klasyczny** – otworzy się GitHub z już zaznaczonymi uprawnieniami `repo` oraz
   `admin:public_key`. Wpisz nazwę, kliknij **Generate token** i skopiuj token.
   *Wariant szczegółowy:* **Utwórz token szczegółowy** → uprawnienia repozytorium: **Administration – Read and write**,
   **Contents – Read and write**, **Metadata – Read-only**.
3. Wklej token w polu **Osobisty token dostępu** i kliknij **Zweryfikuj token i pobierz profil**.
4. Gdy GitHub potwierdzi token, zobaczysz swoją nazwę użytkownika i awatar (także w lewym górnym rogu okna,
   w pasku nagłówka – kliknięcie otwiera ustawienia tokena).
   Token zostaje zapisany w **KDE Wallet** i będzie używany przy następnych uruchomieniach.

### 6.3. Tożsamość git

W **Klucze i Ustawienia → Tożsamość git** wpisz imię i adres e-mail, które git zapisze w commitach, albo kliknij
**Użyj moich danych z GitHuba** (wstawi Twoją nazwę i prywatny adres `…@users.noreply.github.com`, dzięki czemu
prawdziwy e-mail nie trafi do publicznych commitów). Kliknij **Zapisz**.

### 6.4. Język

**Klucze i Ustawienia → Język** albo przełącznik **PL / EN** w nagłówku okna. Cały interfejs zmienia się od razu.

---

## 7. Jak wysłać nowy projekt na GitHuba

1. Przejdź do **Nowy projekt** (`Ctrl+1`).
2. Przeciągnij folder do ramki albo kliknij **Wybierz folder…** (`Ctrl+O`).
3. Wpisz **nazwę repozytorium** (litery, cyfry, `-`, `_`, `.`; bez spacji) i krótki opis, wybierz **prywatne** lub **publiczne**.
4. Zaznacz, czy program ma dodać `README.md`, `.gitignore` (dobrany do rodzaju projektu) i licencję.
5. Obejrzyj wynik kontroli plików (plakietka „Nie znaleziono problemów” albo lista ostrzeżeń).
6. Kliknij **Utwórz i wyślij na GitHub** (`Ctrl+Enter`). Postęp widzisz krok po kroku; szczegóły – w konsoli (`Ctrl+L`).

Jeżeli coś się nie powiedzie, program zatrzyma się na konkretnym kroku, wyjaśni przyczynę i pokaże przycisk
naprawy. Po poprawce wystarczy kliknąć **Spróbuj ponownie** – istniejące już repozytorium zostanie ponownie użyte,
a nie utworzone drugi raz.

### Kontrola przed wysłaniem (pre-flight)

| Sytuacja | Co robi program |
|---|---|
| Plik **> 50 MB** | Ostrzega i pyta, co zrobić. |
| Plik **≥ 100 MB** | Blokuje wysyłkę (limit GitHuba). Możesz **Wykluczyć (.gitignore)** albo **Śledzić przez Git LFS**. |
| Plik wrażliwy (`.env`, `*.pem`, `*.key`, `id_rsa`, …) | Pokazuje go na liście i proponuje **Wyklucz wszystkie oznaczone pliki**. |

---

## 8. Praca z lokalnym projektem

1. **Lokalny projekt** (`Ctrl+2`) → wybierz folder z `.git` (`Ctrl+O`).
2. Zaznacz pliki, które mają trafić do commita, i wpisz **Opis commita** (pierwszy wiersz = podsumowanie).
3. **Zatwierdź i wyślij na GitHub** (`Ctrl+Enter`) albo **Tylko zatwierdź** (`Ctrl+Shift+Enter`).
4. **Pobierz zmiany** ściąga nowości z GitHuba; **Nowa gałąź…** tworzy gałąź; plakietka obok pokazuje stan
   synchronizacji („Wszystko aktualne”, „Do wysłania: N”, „Do pobrania: N”).
5. Jeśli zdalny adres („origin”) to HTTPS, program ostrzeże, że wysyłanie nie działałoby na kluczu SSH, i da
   przycisk **Przełącz na SSH**.

## 9. Moje repozytoria

- **Szukaj** (`Ctrl+F`) działa po nazwie, opisie i języku.
- **Sklonuj repozytorium** zapisuje kopię w folderze `~/Projects` (domyślnie; zmienisz go przyciskiem
  **Zmień folder…**). Gdy repozytorium jest już na dysku, przycisk zmienia się w **Otwórz w Lokalnym projekcie**.
- **Otwórz na GitHubie** otwiera stronę repozytorium w przeglądarce.
- **Opublikuj wydanie…** tworzy wydanie (tag, tytuł, opis – także generowany automatycznie przez GitHuba; można je
  oznaczyć jako wersję wstępną albo zapisać jako szkic) i opcjonalnie dołącza wskazane pliki (binaria, archiwa).
- **Odśwież** (`F5`) pobiera listę od nowa. Przy wejściu do widoku lista odświeża się sama, jeśli ostatnie
  pobranie było dawniej niż 30 sekund temu.

---

## 10. Skróty klawiszowe

| Skrót | Działanie |
|---|---|
| `Ctrl+1` … `Ctrl+4` | Przełączenie widoku |
| `Ctrl+L` | Pokaż / ukryj konsolę |
| `F5` | Odśwież |
| `Ctrl+F` | Szukaj repozytorium |
| `Ctrl+O` | Wybierz folder (Nowy / Lokalny projekt) |
| `Ctrl+Enter` | Utwórz i wyślij / Zatwierdź i wyślij |
| `Ctrl+Shift+Enter` | Tylko zatwierdź (Lokalny projekt) |
| `F1` | O programie / Wsparcie |
| `Ctrl+Q` | Zakończ |

## 11. Wiersz poleceń

```text
repolift [folder]     otwiera program na podanym folderze
repolift --version    wypisuje wersję
repolift --help       pomoc
```

## 12. Gdzie program trzyma dane

| Co | Gdzie |
|---|---|
| Ustawienia (okno, język, ostatnie wartości) | `~/.config/Z3r0x30/repolift.conf` |
| Token GitHub | KDE Wallet, wpis `RepoLift` |
| Klucze SSH | `~/.ssh/` (program tylko je czyta i, na Twoje życzenie, tworzy nowe) |
| Hasło klucza SSH | nigdzie nie jest zapisywane – trafia tylko do `ssh-keygen` / `ssh-add` na czas jednego polecenia (przez środowisko procesu potomnego, nie przez wiersz poleceń) |

---

## 13. Rozwiązywanie problemów

| Objaw | Co zrobić |
|---|---|
| CMake: `Could NOT find Qt6Keychain` | `sudo pacman -S qtkeychain-qt6` |
| CMake: brak `Qt6LinguistTools` | `sudo pacman -S qt6-tools` |
| `makepkg`: brak `fakeroot` / `gcc` | `sudo pacman -S --needed base-devel` |
| Plakietka „SSH: brak dostępu” | Dodaj klucz publiczny na GitHubie (punkt 6.1) i kliknij **Sprawdź połączenie**. Ręcznie: `ssh -T git@github.com`. |
| „SSH: nie zainstalowano” | `sudo pacman -S openssh` |
| Program pyta o hasło klucza przy każdej operacji | Kliknij **Dodaj do ssh-agenta** albo zainstaluj `ksshaskpass`. |
| „Nie można odczytać KDE Wallet” | Zainstaluj `kwallet`, uruchom usługę portfela (menedżer KDE Wallet) i wpisz token ponownie. |
| Plik > 100 MB | Wyklucz go albo zainstaluj `git-lfs` (`sudo pacman -S git-lfs`) i wybierz **Śledź przez Git LFS**. |
| „Token ma za mało uprawnień” | Utwórz token z uprawnieniami z punktu 6.2 i wklej go ponownie. |
| Ikona w pasku zadań jest ogólna | Zainstaluj pakiet (`makepkg -si`) – ikona jest powiązana z plikiem `.desktop`. |

---

## 14. Wersjonowanie (jak podnieść numer wersji)

Numer wersji jest zapisany w dwóch miejscach, a program pokazuje go sam (tytuł okna, pasek stanu, zakładka
**O autorze / Wsparcie**, opcja `--version`):

1. `CMakeLists.txt` → `project(RepoLift VERSION X.Y.Z …)`
2. `PKGBUILD` → `pkgver=X.Y.Z`

Zmień oba numery na ten sam, a następnie zbuduj ponownie.

## 15. Licencja, autor i wsparcie

Program jest udostępniany na licencji **MIT** (plik `LICENSE`).
Autor: **Kowolik Krzysztof (Z3r[0x30])**.

Jeśli RepoLift jest dla Ciebie przydatny i chcesz wesprzeć jego dalszy rozwój, możesz zrobić dobrowolny przelew
bankowy (w programie: **Klucze i Ustawienia → O autorze / Wsparcie** – każdy numer ma przycisk **Kopiuj**):

- **IBAN:** `PL 15 1050 1243 1000 0090 6374 2739`
- **BIC / SWIFT:** `INGBPLPW`

Dziękuję!
