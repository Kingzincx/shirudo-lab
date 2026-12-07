#!/bin/sh
# Prepara o Shirudo dentro do Linux (testado em Ubuntu 26.04 no WSL2).
# Corre a partir da raiz do lab:
#   sh setup/install.sh
# Para saltar a instalação de pacotes (já feita): SKIP_APT=1 sh setup/install.sh
# Segue o quickstart oficial: https://docs.shirudo.dev/start/quickstart.html
set -e
LAB=$(cd "$(dirname "$0")/.." && pwd)

case "$LAB" in
  /mnt/*) echo "O lab está no disco do Windows ($LAB)."
          echo "Clona-o dentro do Linux (ex.: ~/shirudo-lab) e corre daí."
          exit 1 ;;
esac

if [ -z "$SKIP_APT" ]; then
  echo "== Pacotes (pede a tua palavra-passe do Linux)"
  # Precisa de OpenSSL 3.5+: o Ubuntu 24.04 traz a 3.0 e não serve.
  sudo apt-get update
  sudo apt-get install -y git make clang llvm pkg-config curl ca-certificates python3 \
    swtpm swtpm-tools tpm2-tools libtss2-dev libtss2-tcti-swtpm0t64 libelf-dev zlib1g-dev \
    libcurl4-openssl-dev openssl libssl-dev libluajit-5.1-dev qemu-system-x86 docker.io
  sudo apt-get install -y --no-install-recommends isc-dhcp-client libguestfs-tools \
    binutils rsync zstd cloud-image-utils ovmf dracut-core file qemu-utils socat xorriso
  sudo systemctl enable --now docker || true
  sudo usermod -aG kvm,docker "$USER"
fi

echo "== Verificações"
if [ ! -w /dev/kvm ] || ! docker info >/dev/null 2>&1; then
  echo "Ainda não tens acesso ao /dev/kvm ou ao Docker."
  echo "Se acabaste de instalar os pacotes, sai do Linux, corre no PowerShell:"
  echo "  wsl --terminate Ubuntu-26.04"
  echo "e volta a correr: SKIP_APT=1 sh setup/install.sh"
  exit 1
fi
MEM=$(free -g | awk '/Mem:/ {print $2}')
[ "$MEM" -ge 4 ] || echo "AVISO: só ${MEM} GB de RAM no Linux. Vê setup/wslconfig.example."

echo "== Shirudo"
[ -d "$LAB/shirudo" ] || git clone https://github.com/shirudo-dev/shirudo "$LAB/shirudo"
cd "$LAB/shirudo"
testing/vm/kernel-artifact.sh fetch
make
make shirudo-build

cat <<EOF

Feito. Próximo passo, arrancar a VM de teste:
  cd $LAB/shirudo
  TEST_VM_MEMORY=2G make -C testing vm VM_NAME=lab
EOF
