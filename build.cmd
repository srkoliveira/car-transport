@echo off
chcp 65001 >nul
rem Compila, passa no simulador (sem abrir o jogo) e confere as entradas do Kerosene. Nao copia nada para o jogo.
setlocal
cd /d "%~dp0"
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 || exit /b 1
cmake --build build --config Release || exit /b 1
set SIM=build\vhsim\vhsim.exe build\Release\CarTransport.asi
set INI=build\Release\CarTransport.ini
echo.
echo === Simulador ===
rem Nenhuma tecla do mod age, nem ligado, nem com as teclas guardadas pelas versoes antigas.
(echo [options]& echo enabled=1& echo language=pt& echo gate_key=T& echo ramp_key=P)> %INI%
%SIM% --quiet --result PLAYER_PED_ID=7 --key 7 --key 8 --key 9 --key 0 --key T --key P --ticks 10 --expect "log: [CarTransport] ready" --expect-not "toast:" --expect-not "missing native" || exit /b 1
rem As acoes sairam da pagina: so a lista do E tem elas.
%SIM% --quiet --select "Transporte de carros/Abrir ou fechar a tampa" --ticks 5 2>&1 | findstr /c:"has no menu item" >nul || (echo FALHA: a pagina ainda tem as acoes & exit /b 1)
%SIM% --quiet --select "Transporte de carros/Criar ou recolher a rampa" --ticks 5 2>&1 | findstr /c:"has no menu item" >nul || (echo FALHA: a pagina ainda tem as acoes & exit /b 1)
rem Sem test_menu, a pagina de testes nao existe.
%SIM% --quiet --select "Transporte de carros/Qualquer coisa em cima" --ticks 5 2>&1 | findstr /c:"has no menu item" >nul || (echo FALHA: a pagina de testes apareceu sem test_menu & exit /b 1)
(echo [options]& echo language=pt& echo test_menu=1)> %INI%
%SIM% --quiet --result PLAYER_PED_ID=7 --select "Transporte de carros/Criar aqui perto" --ticks 5 --expect "toast: ligue o mod primeiro" --select "Transporte de carros/Mod ligado" --select "Transporte de carros/Abrir ou fechar a tampa" --ticks 10 --expect "toast: nenhuma tampa por perto" --select "Transporte de carros/Criar ou recolher a rampa" --ticks 10 --expect "toast: nenhuma prancha por perto" --select "Transporte de carros/Apagar tudo o que criei" --ticks 5 --expect "toast: apaguei tudo" --expect-not "missing native" || exit /b 1
findstr /x /c:"enabled=1" %INI% >nul || (echo FALHA: a opcao nao foi guardada & exit /b 1)
findstr /x /c:"test_menu=1" %INI% >nul || (echo FALHA: test_menu sumiu & exit /b 1)
rem Em ingles, porque o simulador nao recebe acentos pela linha de comando.
(echo [options]& echo enabled=1& echo test_menu=1)> %INI%
%SIM% --quiet --result PLAYER_PED_ID=7 --select "Car Transport/Create it nearby" --ticks 400 --expect "toast: no room" --select "Car Transport/Car behind the last one" --ticks 5 --expect "toast: make a truck or a trailer first" --select "Car Transport/Anything on top" --ticks 5 --select "Car Transport/The game's own cargo" --ticks 5 --select "Car Transport/Make the last one I saved" --ticks 5 --expect "toast: save a vehicle first" --select "Car Transport/Save the nearest vehicle" --ticks 5 --expect "toast: walk up to" --key F --ticks 10 --expect-not "missing native" || exit /b 1
rem A lista do mod, aberta pela pagina de testes: seta e Enter escolhem, Backspace volta, e ela fecha ao desligar.
%SIM% --quiet --result PLAYER_PED_ID=7 --select "Car Transport/Open the game's list" --ticks 30 --expect "list: open" --key 0x28 --ticks 3 --key 0x0D --ticks 5 --expect "list: picked row 1" --expect "toast: picked" --expect-not "missing native" || exit /b 1
(echo [options]& echo enabled=1& echo test_menu=1)> %INI%
%SIM% --quiet --result PLAYER_PED_ID=7 --select "Car Transport/Open the game's list" --ticks 5 --key 0x08 --ticks 5 --expect "list: closed, the player went back" --select "Car Transport/Open the game's list" --ticks 5 --select "Car Transport/Enabled" --ticks 5 --expect "list: closed, the mod was turned off" --expect-not "missing native" || exit /b 1
rem As quatro acoes pela pagina de testes, sem o Kerosene.
(echo [options]& echo enabled=1& echo test_menu=1)> %INI%
%SIM% --quiet --select "Car Transport/Open or close the tailgate" --ticks 5 --expect "toast: no tailgate nearby" --select "Car Transport/Create or put away the ramp" --ticks 5 --expect "toast: no flatbed nearby" --select "Car Transport/Clear the truck" --ticks 5 --expect "toast: no truck to clear" --select "Car Transport/Tie down or release what is on top" --ticks 5 --expect "toast: no vehicle on top" || exit /b 1
rem Os testes novos, sem nada por perto, e o registro do mod: so existe com test_menu.
del /q build\Release\CarTransport-log.txt 2>nul
(echo [options]& echo enabled=1)> %INI%
%SIM% --quiet --ticks 5 --expect "ready" || exit /b 1
if exist build\Release\CarTransport-log.txt (echo FALHA: o registro apareceu sem test_menu & exit /b 1)
(echo [options]& echo enabled=1& echo test_menu=1)> %INI%
%SIM% --quiet --result PLAYER_PED_ID=7 --select "Car Transport/Examine the nearest truck" --ticks 5 --expect "toast: walk up to the truck" --select "Car Transport/Tie or release the game's way" --ticks 5 --expect "toast: no vehicle on top" --select "Car Transport/Firm floor: put or remove" --ticks 5 --expect "toast: no flatbed nearby" --select "Car Transport/Firm floor: raise 2 cm" --ticks 5 --expect "toast: put the firm floor first" --expect-not "missing native" || exit /b 1
findstr /c:"walk up to the truck" build\Release\CarTransport-log.txt >nul || (echo FALHA: o registro do mod nao foi escrito & exit /b 1)
%SIM% --quiet --ticks 5 --expect "ready" || exit /b 1
findstr /c:"walk up to the truck" build\Release\CarTransport-log.txt >nul || (echo FALHA: o registro anterior se perdeu & exit /b 1)
rem A trava do caminhao com a rampa: vem desligada, e ligar fica guardado.
(echo [options]& echo enabled=1)> %INI%
%SIM% --quiet --result PLAYER_PED_ID=7 --select "Car Transport/Lock the truck with the ramp" --ticks 5 --expect "ready" --expect-not "missing native" || exit /b 1
findstr /x /c:"lock_truck=1" %INI% >nul || (echo FALHA: a opcao da trava nao foi guardada & exit /b 1)
rem O Debug: liga e guarda a opcao, abre o registro sem test_menu, e avisa quando o print falha (o simulador nao tem tela).
del /q build\Release\CarTransport-log.txt
(echo [options]& echo enabled=1)> %INI%
%SIM% --quiet --result PLAYER_PED_ID=7 --select "Car Transport/Screenshot when Clear fails" --ticks 5 --select "Car Transport/Take a screenshot now" --ticks 5 --expect "toast: the screenshot failed" --expect-not "missing native" || exit /b 1
findstr /x /c:"debug_shot=1" %INI% >nul || (echo FALHA: a opcao do Debug nao foi guardada & exit /b 1)
findstr /c:"the screenshot failed" build\Release\CarTransport-log.txt >nul || (echo FALHA: o Debug nao abriu o registro & exit /b 1)
rmdir build\Release\CarTransport-prints
del /q %INI% build\Release\CarTransport-log.txt
rem A versao publica: sem Testes, sem Debug e sem a escolha das rodas, mesmo com as opcoes antigas no .ini; as opcoes dela funcionam.
set PUB=build\vhsim\vhsim.exe build\public\Release\CarTransport.asi
set PINI=build\public\Release\CarTransport.ini
del /q build\public\Release\CarTransport-log.txt 2>nul
(echo [options]& echo enabled=1& echo test_menu=1& echo debug_shot=1)> %PINI%
for %%T in ("Examine the nearest truck" "Open the game's list" "Screenshot when Clear fails" "Take a screenshot now" "Hold the wheels" "Open or close the tailgate") do (
  %PUB% --quiet --select "Car Transport/%%~T" --ticks 5 2>&1 | findstr /c:"has no menu item" >nul || (echo FALHA: a versao publica ainda tem %%T & exit /b 1)
)
if exist build\public\Release\CarTransport-log.txt (echo FALHA: o registro apareceu na versao publica sem log=1 & exit /b 1)
(echo [options]& echo language=en& echo gate_key=T& echo load_key=0& echo clear_key=8& echo log=1)> %PINI%
%PUB% --quiet --result PLAYER_PED_ID=7 --select "Car Transport/Create it nearby" --ticks 5 --expect "toast: turn the mod on first" --select "Car Transport/Enabled" --select "Car Transport/Lock the truck with the ramp" --select "Car Transport/Create it nearby" --ticks 400 --expect "toast: no room" --select "Car Transport/Delete everything I made" --ticks 5 --expect "toast: deleted everything" --expect-not "missing native" || exit /b 1
findstr /x /c:"enabled=1" %PINI% >nul || (echo FALHA: a versao publica nao guardou a opcao & exit /b 1)
findstr /x /c:"lock_truck=1" %PINI% >nul || (echo FALHA: a versao publica nao guardou a trava & exit /b 1)
findstr /c:"version 2.0.0 (" build\public\Release\CarTransport-log.txt >nul || (echo FALHA: log=1 nao abriu o registro & exit /b 1)
del /q %PINI% build\public\Release\CarTransport-log.txt
echo.
echo === Entradas do Kerosene ===
for %%E in (kerosene_addon_info kerosene_addon_init kerosene_addon_manifest) do (
  findstr /m /c:"%%E" build\Release\CarTransport.asi >nul || (echo FALTA %%E & exit /b 1)
  findstr /m /c:"%%E" build\public\Release\CarTransport.asi >nul || (echo FALTA %%E & exit /b 1)
  echo   %%E: ok
)
echo Pronto: build\Release\CarTransport.asi e, para publicar, build\public\Release\CarTransport.asi
