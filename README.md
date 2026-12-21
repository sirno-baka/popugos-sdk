# PopugOS SDK

Отдельный SDK-репозиторий для кастомного Rust toolchain и PopugOS-патчей `mio`, `socket2` и `tokio`.

Цель: Popug OS остаётся отдельным проектом. SDK можно обновлять, пушить и перелинковывать независимо от ядра.

## Структура

```text
popugos-sdk/
├── Makefile
├── repos.env
├── local.env.example
├── scripts/
└── sources/            # gitignored: clone или symlink на рабочие деревья
```

## Локальная разработка

Пример путей в `local.env`:

```text
/path/to/projects/rust
/path/to/projects/mio
/path/to/projects/socket2
/path/to/projects/tokio-popugos
```

Подключить их к SDK:

```bash
make link-local
make status
```

После изменений в Rust/std собрать свежий toolchain и перелинковать rustup:

```bash
make fresh
```

Для сборки сетевых std-приложений соберите OpenSSL и создайте Cargo overlay:

```bash
make openssl
make dev-config
```

SDK создаст игнорируемый файл Felix `std-apps/.cargo/config.local.toml` с путями
к текущим исходникам Mio/socket2/Tokio и патченым libc/native-tls. Для сборки
PopugOS этот overlay обязателен. `make dev-config-remove` удаляет локальный
overlay, но сборка std-приложений с OpenSSL после этого потребует его повторного
создания.

## Git / новая машина

`repos.env` хранит публичные URL, ветки и точные ревизии. `sources/` и `.state/`
не коммитятся. Укажите путь к клону Felix в `local.env` по примеру
`local.env.example`, затем выполните:

```bash
git clone <popugos-sdk-repo>
cd popugos-sdk
make sync
make toolchain
make openssl
make dev-config
```

Далее, из каталога Felix: `make std-runtime-apps`. Зафиксированные ревизии
форков должны быть доступны на их remotes.

## Что строит toolchain

Используется уже проверенная для PopugOS stage1-схема:

```bash
BOOTSTRAP_SKIP_TARGET_SANITY=1 \
./x.py build --stage 1 library/std library/proc_macro \
  --target x86_64-unknown-linux-gnu,i686-unknown-popugos
```

Получившийся sysroot:

```text
sources/rust/build/x86_64-unknown-linux-gnu/stage1
```

регистрируется как custom rustup toolchain `popugos`.

## Важное

SDK не выполняет `git push` и не коммитит изменения автоматически. Рабочие деревья остаются обычными отдельными git-репозиториями; их можно править в RustRover и пушить независимо.

## Общий C/Rust runtime

SDK собирает Newlib libc/libm и backend Popug OS в один `libpopugosrt.a`.
Собранная этим SDK Rust std и C-программы используют общую кучу, errno,
таблицу TLS и окружение внутри процесса. C-программы собираются через
`bin/popugos-cc hello.c -o hello`; для обновления std вместе с runtime нужен
`make fresh`.

Поддерживаемые функции, ограничения ядра и команды проверки описаны в
[runtime/README.md](runtime/README.md). Из дерева Popug OS команда `make smoke-runtime`
проверяет совместную работу C/Rust и libc в QEMU, в том числе на 64 МиБ RAM.

## OpenSSL for PopugOS applications

After building the C runtime, run `make openssl`. It downloads the pinned
OpenSSL 3.5.10 release, verifies its SHA-256, applies the PopugOS platform patch,
and builds static threaded libraries against the SDK runtime. For offline builds,
set `OPENSSL_ARCHIVE` to the verified release archive. For port development,
`OPENSSL_SRC` may point to a prepared local source tree. No Links directory is
needed. `make dev-config` prepares and patches the pinned libc and native-tls
crates, and writes the local Cargo configuration. The Rust applications then use
OpenSSL through native-tls.

Applications require a valid RTC and a trusted CA bundle
at `/etc/ssl/cert.pem` in the guest. The current kernel random source still needs
an entropy-quality review before use for production cryptography.

`make sync` checks out the precise fork revisions recorded in `repos.env` (local
symlink development is unchanged). The pinned commits must be available on
their respective remotes for a fresh checkout.
