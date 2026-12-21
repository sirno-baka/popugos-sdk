SHELL := /bin/bash

.PHONY: help link-local sync build-toolchain link-toolchain toolchain fresh status dev-config dev-config-remove

help:
	@echo "PopugOS SDK"
	@echo
	@echo "  make link-local      Link SDK sources to local RustRoverProjects worktrees"
	@echo "  make sync            Clone/update repositories from repos.env"
	@echo "  make build-toolchain Build stage1 rustc + host/PopugOS std/proc_macro"
	@echo "  make link-toolchain  Register the built stage1 as rustup toolchain 'popugos'"
	@echo "  make toolchain       build-toolchain + link-toolchain"
	@echo "  make fresh           Rebuild and re-link the current local/custom Rust tree"
	@echo "  make dev-config      Make Felix std-apps use SDK Mio/socket2/Tokio worktrees"
	@echo "  make dev-config-remove  Return Felix std-apps to portable git dependencies"
	@echo "  make status          Show source branches/commits and toolchain state"

link-local:
	@bash scripts/link-local.sh

sync:
	@bash scripts/sync.sh

build-toolchain:
	@bash scripts/build-toolchain.sh

link-toolchain:
	@bash scripts/link-toolchain.sh

toolchain: build-toolchain link-toolchain

fresh: toolchain

dev-config:
	@bash scripts/dev-config.sh

dev-config-remove:
	@bash scripts/dev-config-remove.sh

status:
	@bash scripts/status.sh

.PHONY: runtime
runtime:
	@bash scripts/build-runtime.sh

.PHONY: runtime-test
runtime-test:
	bash scripts/test-runtime.sh

.PHONY: openssl rust-tls
openssl:
	@bash scripts/build-openssl.sh

rust-tls:
	@bash scripts/prepare-rust-tls.sh
