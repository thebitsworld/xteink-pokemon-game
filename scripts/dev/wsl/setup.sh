# Once, as root in a fresh Ubuntu 24.04 distro:
#   wsl --install -d Ubuntu-24.04 --name xteink-build --no-launch
#   wsl -d xteink-build -u root -- bash /mnt/c/projects/xteink-pokemon-game/scripts/dev/wsl/setup.sh
# then, as dev: bash setup-pio.sh (about 15 GB of toolchains). Ubuntu's GCC 13 is older than what the tests are run with.
MAIN=${MAIN:-/mnt/c/projects/xteink-pokemon-game}
set -u
id dev >/dev/null 2>&1 || useradd -m -s /bin/bash dev
printf '[user]\ndefault=dev\n[interop]\nappendWindowsPath=false\n' > /etc/wsl.conf
export DEBIAN_FRONTEND=noninteractive
( apt-get update -qq && apt-get install -y -qq build-essential cmake ninja-build pkg-config libexpat1-dev zlib1g-dev libsdl2-dev libssl-dev libwolfssl-dev python3-venv python3-pil python3-fonttools git curl unzip g++-14 dosfstools ccache > /tmp/apt.log 2>&1; echo "apt rc=$?"; tail -2 /tmp/apt.log ) &
su - dev -c "MAIN=$MAIN"'
git config --global --add safe.directory "*"
git config --global core.autocrlf false
clone() { [ -d ~/$1 ] || git clone -q $MAIN ~/$1; cd ~/$1 && git submodule update -q --init --recursive; echo "$1 rc=$? $(git log --oneline -1)"; }
clone xpg-main & clone xpg-plus & wait
curl -LsSf https://astral.sh/uv/install.sh -o /tmp/uv.sh && sh /tmp/uv.sh >/dev/null 2>&1; echo "uv rc=$?"
' &
wait

update-alternatives --install /usr/bin/gcc gcc /usr/bin/gcc-14 100 --slave /usr/bin/g++ g++ /usr/bin/g++-14
