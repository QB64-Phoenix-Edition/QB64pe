# Argument 1: If not blank, qb64pe will not be started after compiltaion

# Change to the directory where the script is located
cd "$(dirname "$0")"

dont_run="$1"

Pause() {
  OLDCONFIG=`stty -g`
  stty -icanon -echo min 1 time 0
  dd count=1 2>/dev/null
  stty $OLDCONFIG
}

echo "QB64-PE Setup"
echo ""

find . -name "*.command" -exec chmod +x {} \;

if [ -z "$(which clang++)" ]; then
  echo "Apple's C++ compiler not found."
  echo "Attempting to install Apple's Command Line Tools for Xcode..."
  echo "After installation is finished, run this setup script again."
  xcode-select --install
  [ -z "$dont_run" ] && Pause
  exit 1
fi

echo "Building 'QB64-PE'"
make OS=osx clean
make OS=osx BUILD_QB64=y -j3

echo ""
if [ -f ./qb64pe ]; then
  echo "Creating 'QB64-PE.app'"
  version=$(sed -n 's/^Version\$ = "\(.*\)".*/\1/p' ./source/global/version.bas)
  have_app=
  if /bin/bash ./internal/support/macos/make_app.sh --binary ./qb64pe --app ./QB64-PE.app \
      --id org.qb64pe.ide --version "${version:-1.0}" --icon ./source/qb64pe.icns --root "$PWD"; then
    have_app=y
  else
    echo "Could not create 'QB64-PE.app', use './qb64pe' instead."
  fi

  if [ -z "$dont_run" ]; then
    echo "Launching 'QB64-PE'"
    if [ -n "$have_app" ]; then
      open ./QB64-PE.app
    else
      ./qb64pe
    fi
  fi
  echo ""
  if [ -n "$have_app" ]; then
    echo "Note: 'QB64-PE.app' is located in same folder as this setup program."
    echo "It can be moved to the Applications folder or added to the Dock, but this"
    echo "folder has to stay where it is. Run this setup again if you move it."
  else
    echo "Note: 'qb64pe' is located in same folder as this setup program."
  fi
  echo "Press any key to continue..."
  [ -z "$dont_run" ] && Pause
  exit 0
else
  echo "Compilation of QB64-PE failed!"
  [ -z "$dont_run" ] && Pause
  exit 1
fi
