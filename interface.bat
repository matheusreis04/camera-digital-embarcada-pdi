@echo off
rem Abre a interface grafica do projeto (duplo clique neste arquivo).
rem Na primeira vez cria o ambiente virtual .venv e instala as dependencias
rem de requirements.txt; depois so abre a interface com o Python do .venv.
cd /d "%~dp0"
if not exist ".venv\Scripts\pythonw.exe" (
    echo Criando o ambiente virtual .venv ^(so na primeira vez^)...
    py -m venv .venv || (echo Falha ao criar o .venv. O Python esta instalado? & pause & exit /b 1)
    ".venv\Scripts\python.exe" -m pip install --upgrade pip
    ".venv\Scripts\python.exe" -m pip install -r requirements.txt || (echo Falha ao instalar as dependencias. & pause & exit /b 1)
)
start "" ".venv\Scripts\pythonw.exe" ferramentas\interface.py
