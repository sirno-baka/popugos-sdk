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

Чтобы `std-apps` Popug OS временно использовал именно текущие локальные worktree Mio/socket2/Tokio вместо git-версий:

```bash
make dev-config
```

SDK создаст игнорируемый файл Popug OS `std-apps/.cargo/config.local.toml`. Вернуться к portable git dependencies:

```bash
make dev-config-remove
```

После этого доступны обычные команды:

```bash
rustc +popugos -vV
cargo +popugos build --target i686-unknown-popugos
```

## Git / новая машина

`repos.env` хранит публичные URL и ветки. `sources/` не коммитится.

```bash
git clone <popugos-sdk-repo>
cd popugos-sdk
make sync
make toolchain
```

Rust, mio, socket2 и Tokio настроены на форки `sirno-baka`; ветки задаются в `repos.env`. Popug OS по умолчанию использует git-зависимости, а локальный SDK overlay включается отдельно через `make dev-config`.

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
