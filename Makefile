LOCAL_INCLUDES = -I. -Isrc -Itests -Itools/native
.DEFAULT_GOAL := all

.PHONY: profile-proxy
profile-proxy: build/PlayFabGameSave.dll

build/profile_exports.obj: tools/build_profile_proxy.py | build
	python3 tools/build_profile_proxy.py

build/profile_proxy.obj: src/profiles/save_proxy.c src/profiles/save_io.h src/profiles/snapshot.h src/profiles/profile_state.h src/profiles/native_folder.h build/profile_exports.obj
	clang $(CPPFLAGS) $(CFLAGS) -Ibuild -c $< -o $@

build/PlayFabGameSave.dll: build/profile_proxy.obj build/profile_exports.obj build/launcher_stack.obj
	lld-link /dll /entry:entry /nodefaultlib /machine:x64 /def:build/profile_exports.def /out:$@ $^ $(LIBS) /usr/lib/wine/x86_64-windows/libwinhttp.a

build/test_profile_proxy.obj: tests/test_profile_proxy.c src/profiles/profile_session.h src/profiles/profile_state.h src/profiles/native_folder.h | build
	clang $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/test_profile_proxy.exe: build/test_profile_proxy.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)

build/profile_original_fixture.obj: tests/profile_original_fixture.c | build
	clang $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/profile_original_fixture.dll: build/profile_original_fixture.obj
	lld-link /dll /noentry /nodefaultlib /machine:x64 /out:$@ $^

.PHONY: profile-fixture
profile-fixture: build/test_profile_snapshot
	./build/test_profile_snapshot
	python3 -m unittest discover -s tests -p test_profile_server.py -v

build/test_profile_snapshot: tests/test_profile_snapshot.c src/profiles/snapshot.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined $< -o $@
vpath %.c $(wildcard src/*/) tests tools/native

.PHONY: skid-fixture
skid-fixture: build/test_skid_marks build/test_skid_native_queue build/test_skid_probe build/test_skid_pipeline build/test_skid_registration
	./build/test_skid_marks tests/fixtures/world-skids-20261104.bin
	./build/test_skid_native_queue tests/fixtures/skid-native-producer.bin tests/fixtures/world-skids-20261104.bin
	./build/test_skid_probe tests/fixtures/world-skids-20261104.bin
	./build/test_skid_pipeline tests/fixtures/world-skids-20261104.bin tests/fixtures/world-skid-seed-20261104.bin
	./build/test_skid_registration tests/fixtures/skid-native-register.bin tests/fixtures/skid-native-unregister.bin

build/test_skid_marks: tests/test_skid_marks.c src/world/skid_marks.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined $< -o $@

build/test_skid_native_queue: tests/test_skid_native_queue.c src/world/skid_marks.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror $< -o $@

build/test_skid_probe: tests/test_skid_probe.c tools/native/skid_probe.h src/world/skid_marks.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined $< -o $@

build/test_skid_pipeline: tests/test_skid_pipeline.c src/world/skid_source.h src/world/skid_native.h src/world/skid_wire.h src/world/skid_marks.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined $< -o $@

build/test_skid_registration: tests/test_skid_registration.c | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror $< -o $@

build/spawn_once.obj build/launcher.obj build/chat_fixture.obj: src/world/skid_wire.h src/world/skid_marks.h
build/spawn_once.obj: src/world/skid_network.h src/world/skid_source.h src/world/skid_entries.h src/world/skid_native.h
build/module_hook.h: src/world/skid_native.h src/world/skid_wire.h src/world/skid_marks.h

CPPFLAGS = -isystem /usr/include/wine/windows -isystem /usr/include/wine/msvcrt

build/test_garage_probe: tests/test_garage_probe.c src/accounts/garage_probe_core.h src/accounts/garage_probe_shared.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined $< -o $@
build/test_garage_wire_bounds: tests/test_garage_wire_bounds.c src/accounts/garage_wire.h src/session/auth_wire.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined $< -o $@
build/test_garage_rows: tests/test_garage_rows.c src/accounts/garage_rows.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined $< -o $@
build/test_garage_presentation: tests/test_garage_presentation.c src/accounts/garage_presentation.h src/accounts/garage_wire.h src/accounts/account_view.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined $< -o $@
build/test_garage_filter: tests/test_garage_filter.c src/accounts/garage_filter.h src/accounts/garage_presentation.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined $< -o $@
build/garage_rows_native.obj: src/accounts/garage_rows_native.c src/accounts/garage_rows.h src/accounts/garage_rows_shared.h src/accounts/account_bar_locator.h src/native/process_support.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/garage-rows.dll: build/garage_rows_native.obj build/launcher_stack.obj
	lld-link /dll /entry:DllMain /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/garage_rows_blob.h: build/garage-rows.dll tools/build_garage_rows.py
	python3 tools/build_garage_rows.py
build/garage_rows_host.obj: src/accounts/garage_rows_host.c src/accounts/garage_rows_shared.h build/garage_rows_blob.h src/native/process_support.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/garage-rows.exe: build/garage_rows_host.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/test_garage_rows_native.obj: tests/test_garage_rows_native.c src/accounts/garage_rows_native.c src/accounts/garage_rows.h src/accounts/garage_rows_shared.h src/accounts/account_bar_locator.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/test_garage_rows_native.exe: build/test_garage_rows_native.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/test_garage_filter_native.obj: tests/test_garage_filter_native.c src/accounts/garage_filter_native.c src/accounts/garage_filter_native_api.h src/accounts/garage_selection_native.h src/accounts/garage_popup_options.h src/accounts/garage_delivery_native.h src/accounts/garage_delivery_popup_native.h src/accounts/garage_delivery_actions_native.h src/accounts/garage_catalog_native.h src/accounts/garage_filter.h src/accounts/garage_filter_shared.h src/accounts/garage_filter_contract.h src/accounts/account_bar_locator.h src/accounts/garage_fault.h src/native/process_support.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/test_garage_filter_native.exe: build/test_garage_filter_native.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/test_garage_selection_native.obj: tests/test_garage_selection_native.c src/accounts/garage_selection_native.h src/accounts/garage_popup_options.h src/accounts/garage_filter_shared.h src/accounts/garage_presentation.h src/accounts/account_bar_locator.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/test_garage_selection_native.exe: build/test_garage_selection_native.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/test_garage_delivery_native.obj: tests/test_garage_delivery_native.c src/accounts/garage_delivery_native.h src/accounts/garage_delivery_actions_native.h src/accounts/garage_filter_shared.h src/accounts/garage_filter.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/test_garage_delivery_native.exe: build/test_garage_delivery_native.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/test_garage_delivery_host.obj: tests/test_garage_delivery_host.c src/accounts/garage_host.h src/accounts/garage_filter_shared.h build/garage_filter_blob.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/test_garage_delivery_host.exe: build/test_garage_delivery_host.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/test_presentation_retirement.obj: tests/test_presentation_retirement.c src/accounts/account_host.h src/accounts/garage_host.h src/accounts/account_shared.h src/accounts/garage_filter_shared.h build/account_native_blob.h build/garage_filter_blob.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -Wno-unused-const-variable -c $< -o $@
build/test_presentation_retirement.exe: build/test_presentation_retirement.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/test_purchase_client.obj: tests/test_purchase_client.c src/accounts/purchase_wire.h src/accounts/purchase_journal.h src/accounts/account_view.h src/session/auth_wire.h src/session/auth_crypto.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/test_purchase_client.exe: build/test_purchase_client.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/test_purchase_completion_native.obj: tests/test_purchase_completion_native.c src/accounts/purchase_completion.h src/accounts/purchase_back.h src/accounts/purchase_shared.h src/accounts/purchase_wire.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/test_purchase_completion_native.exe: build/test_purchase_completion_native.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/garage_filter_native.obj: src/accounts/garage_filter_native.c src/accounts/garage_filter_native_api.h src/accounts/garage_selection_native.h src/accounts/garage_popup_options.h src/accounts/garage_delivery_native.h src/accounts/garage_delivery_popup_native.h src/accounts/garage_delivery_actions_native.h src/accounts/garage_catalog_native.h src/accounts/garage_filter_shared.h src/accounts/garage_filter_contract.h src/accounts/garage_filter.h src/accounts/account_bar_locator.h src/accounts/garage_fault.h | build src/accounts/garage_car_bar_native.h src/accounts/garage_car_bar_driver_native.h
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/garage_stock_prepare.c: src/vehicles/remote_model.c tools/build_garage_stock_prepare.py | build
	python3 tools/build_garage_stock_prepare.py
build/garage_stock_prepare.obj: build/garage_stock_prepare.c src/vehicles/remote_model.h src/vehicles/spawn_command.h src/customization/car_spec.h
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/garage_filter_native.obj: src/accounts/garage_paint_native.h src/accounts/garage_thumbnail_catalog_native.h src/accounts/garage_thumbnail_render_native.h tools/native/garage_thumbnail_memory.h tools/native/garage_thumbnail_cells_native.h tools/native/thumbnail_private_mount.h
build/garage-filter.dll: build/garage_filter_native.obj build/garage_stock_prepare.obj build/launcher_stack.obj
	lld-link /dll /entry:DllMain /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/garage_filter_blob.h: build/garage-filter.dll tools/build_garage_filter.py
	python3 tools/build_garage_filter.py
build/garage_filter_status.obj: tools/native/garage_filter_status.c src/accounts/garage_filter_shared.h src/native/process_support.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/garage_filter_status.obj: src/accounts/garage_presentation.h src/accounts/garage_wire.h
build/garage-filter-status.exe: build/garage_filter_status.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/garage_fault_status.obj: tools/native/garage_fault_status.c src/accounts/garage_fault.h src/native/process_support.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/garage-fault-status.exe: build/garage_fault_status.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/client.obj: build/garage_filter_blob.h
build/purchase_native.obj: src/accounts/purchase_native.c src/accounts/purchase_popup.h src/accounts/purchase_browser.h src/accounts/purchase_completion.h src/accounts/purchase_back.h src/accounts/purchase_paint_native.h src/accounts/purchase_native_contract.h src/accounts/purchase_shared.h src/accounts/purchase_wire.h src/accounts/account_bar_locator.h src/native/process_support.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/purchase-native.dll: build/purchase_native.obj build/launcher_stack.obj
	lld-link /dll /entry:DllMain /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/purchase_native_blob.h: build/purchase-native.dll tools/build_purchase_native.py
	python3 tools/build_purchase_native.py
build/client.obj: build/purchase_native_blob.h src/accounts/purchase_host.h src/accounts/purchase_shared.h src/accounts/purchase_wire.h src/accounts/purchase_journal.h
build/purchase_status.obj: tools/native/purchase_status.c src/accounts/purchase_shared.h src/native/process_support.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/purchase_status.obj: src/accounts/purchase_wire.h
build/purchase-status.exe: build/purchase_status.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/garage_probe.obj: src/accounts/garage_probe.c src/accounts/garage_probe_core.h src/accounts/garage_probe_shared.h src/native/process_support.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/garage-probe.dll: build/garage_probe.obj build/launcher_stack.obj
	lld-link /dll /entry:DllMain /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/garage_probe_blob.h: build/garage-probe.dll tools/build_garage_probe.py
	python3 tools/build_garage_probe.py
build/garage_probe_host.obj: src/accounts/garage_probe_host.c src/accounts/garage_probe_shared.h build/garage_probe_blob.h src/native/process_support.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/garage-probe.exe: build/garage_probe_host.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/test_garage_probe_native.obj: tests/test_garage_probe_native.c src/accounts/garage_probe.c src/accounts/garage_probe_core.h src/accounts/garage_probe_shared.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/test_garage_probe_native.exe: build/test_garage_probe_native.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)

build/account_native.obj: src/accounts/account_native.c src/accounts/account_properties.h src/accounts/account_shared.h src/accounts/account_string.h src/accounts/account_view.h src/accounts/account_bar_locator.h src/accounts/account_level.h src/native/process_support.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/account-native.dll: build/account_native.obj build/launcher_stack.obj
	lld-link /dll /entry:DllMain /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/account_native_blob.h: build/account-native.dll tools/build_account_native.py
	python3 tools/build_account_native.py
build/account_native.obj build/test_account_native.obj: src/accounts/account_level_policy.h
build/test_account_native.obj: tests/test_account_native.c tests/account_bar_memory_fixture.h src/accounts/account_native.c src/accounts/account_properties.h src/accounts/account_shared.h src/accounts/account_string.h src/accounts/account_view.h src/accounts/account_bar_locator.h src/accounts/account_level.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/test_account_native.exe: build/test_account_native.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/account_trial.obj: src/accounts/account_trial.c src/accounts/account_host.h src/accounts/account_wire.h src/accounts/account_view.h build/account_native_blob.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/account-trial.exe: build/account_trial.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS) /usr/lib/wine/x86_64-windows/libws2_32.a

.PHONY: account-view-fixture
account-view-fixture: build/test_account_view build/test_account_properties build/test_account_string build/test_account_bar_locator build/test_account_level build/test_account_level_policy
	./build/test_account_view
	./build/test_account_properties
	./build/test_account_string
	./build/test_account_bar_locator
	./build/test_account_level
	./build/test_account_level_policy
build/test_account_level_policy: tests/test_account_level_policy.c src/accounts/account_level_policy.h src/accounts/account_view.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined $< -o $@
build/test_account_level: tests/test_account_level.c src/accounts/account_level.h src/accounts/account_view.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined $< -o $@
build/test_account_bar_locator: tests/test_account_bar_locator.c src/accounts/account_bar_locator.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined $< -o $@
build/test_account_string: tests/test_account_string.c src/accounts/account_string.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined $< -o $@
build/test_account_properties: tests/test_account_properties.c src/accounts/account_properties.h src/accounts/account_view.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined $< -o $@
build/test_account_view: tests/test_account_view.c src/accounts/account_view.h src/session/auth_crypto.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined $< -o $@

CFLAGS = $(LOCAL_INCLUDES) --target=x86_64-w64-windows-gnu -O2 -Wall -Wextra -fno-stack-protector -fno-builtin
LIBS = /usr/lib/wine/x86_64-windows/libkernel32.a /usr/lib/wine/x86_64-windows/libadvapi32.a /usr/lib/wine/x86_64-windows/libucrtbase.a

.PHONY: all debug-fixture
all: build/native_probe.exe build/test_native_probe.exe
debug-fixture: build/debug_fixture.exe

.PHONY: move-fixture
move-fixture: build/test_move_hook.exe

# Standalone host fixture for request ABI/ownership code also embedded in the native module.
.PHONY: audio-request-fixture
audio-request-fixture: build/test_audio_request_prototype
	./build/test_audio_request_prototype

build/test_audio_request_prototype: src/audio/audio_request_prototype.c src/audio/audio_request_prototype.h tests/test_audio_request_prototype.c src/vehicles/spawn_command.h src/motion/pose_smoothing.h src/motion/engine_state.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror src/audio/audio_request_prototype.c tests/test_audio_request_prototype.c -o $@

.PHONY: audio-completion-fixture
audio-completion-fixture: build/test_audio_completion_bridge
	./build/test_audio_completion_bridge

build/test_audio_completion_bridge: src/audio/audio_request_prototype.c src/audio/audio_request_prototype.h src/audio/audio_completion_bridge.c src/audio/audio_completion_bridge.h tests/test_audio_completion_bridge.c src/vehicles/spawn_command.h src/motion/pose_smoothing.h src/motion/engine_state.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -pthread src/audio/audio_request_prototype.c src/audio/audio_completion_bridge.c tests/test_audio_completion_bridge.c -o $@

.PHONY: audio-callback-fixture audio-callback-windows-fixture
audio-callback-fixture: build/test_audio_callback_adapter
	./build/test_audio_callback_adapter

build/test_audio_callback_adapter: src/audio/audio_request_prototype.c src/audio/audio_request_prototype.h src/audio/audio_completion_bridge.c src/audio/audio_completion_bridge.h src/audio/audio_callback_adapter.c src/audio/audio_callback_adapter.h tests/test_audio_callback_adapter.c tests/native_audio_move_fixture.h src/vehicles/spawn_command.h src/motion/pose_smoothing.h src/motion/engine_state.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -pthread src/audio/audio_request_prototype.c src/audio/audio_completion_bridge.c src/audio/audio_callback_adapter.c tests/test_audio_callback_adapter.c -o $@

audio-callback-windows-fixture: build/test_audio_callback_adapter.exe

build/audio_request_prototype.obj: src/audio/audio_request_prototype.c src/audio/audio_request_prototype.h src/vehicles/spawn_command.h src/motion/pose_smoothing.h src/motion/engine_state.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -c $< -o $@

build/audio_completion_bridge.obj: src/audio/audio_completion_bridge.c src/audio/audio_completion_bridge.h src/audio/audio_request_prototype.h src/vehicles/spawn_command.h src/motion/pose_smoothing.h src/motion/engine_state.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -c $< -o $@

build/audio_callback_adapter.obj: src/audio/audio_callback_adapter.c src/audio/audio_callback_adapter.h src/audio/audio_completion_bridge.h src/audio/audio_request_prototype.h src/vehicles/spawn_command.h src/motion/pose_smoothing.h src/motion/engine_state.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -c $< -o $@

build/test_audio_callback_adapter.obj: tests/test_audio_callback_adapter.c src/audio/audio_callback_adapter.h src/audio/audio_completion_bridge.h src/audio/audio_request_prototype.h tests/native_audio_move_fixture.h src/vehicles/spawn_command.h src/motion/pose_smoothing.h src/motion/engine_state.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -c $< -o $@

build/test_audio_callback_adapter.exe: build/audio_request_prototype.obj build/audio_completion_bridge.obj build/audio_callback_adapter.obj build/test_audio_callback_adapter.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)

build/audio_callback_hook.h: tools/build_audio_callback_hook.py src/audio/audio_request_prototype.c src/audio/audio_request_prototype.h src/audio/audio_completion_bridge.c src/audio/audio_completion_bridge.h src/audio/audio_callback_adapter.c src/audio/audio_callback_adapter.h src/vehicles/spawn_command.h src/motion/pose_smoothing.h src/motion/engine_state.h | build
	python3 tools/build_audio_callback_hook.py

.PHONY: audio-callback-pic-fixture audio-callback-pic-windows-fixture
audio-callback-pic-fixture: build/test_audio_callback_pic
	./build/test_audio_callback_pic

# Deliberately do not link src/audio/audio_callback_adapter.c: every adapter entry and
# functor method must execute from the relocated module, without a host fallback.
build/test_audio_callback_pic: src/audio/audio_request_prototype.c src/audio/audio_request_prototype.h src/audio/audio_completion_bridge.c src/audio/audio_completion_bridge.h src/audio/audio_callback_adapter.h tests/test_audio_callback_adapter.c tests/native_audio_move_fixture.h build/audio_callback_hook.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -pthread -DAUDIO_CALLBACK_PIC_FIXTURE src/audio/audio_request_prototype.c src/audio/audio_completion_bridge.c tests/test_audio_callback_adapter.c -o $@

audio-callback-pic-windows-fixture: build/test_audio_callback_pic.exe

build/test_audio_callback_pic.obj: tests/test_audio_callback_adapter.c src/audio/audio_callback_adapter.h src/audio/audio_completion_bridge.h src/audio/audio_request_prototype.h tests/native_audio_move_fixture.h build/audio_callback_hook.h src/vehicles/spawn_command.h src/motion/pose_smoothing.h src/motion/engine_state.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -DAUDIO_CALLBACK_PIC_FIXTURE -c $< -o $@

build/test_audio_callback_pic.exe: build/audio_request_prototype.obj build/audio_completion_bridge.obj build/test_audio_callback_pic.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)

build/audio_live_hook.h: tools/build_audio_callback_hook.py src/audio/audio_live.c src/audio/audio_live.h src/audio/audio_request_prototype.c src/audio/audio_request_prototype.h src/audio/audio_completion_bridge.c src/audio/audio_completion_bridge.h src/audio/audio_callback_adapter.c src/audio/audio_callback_adapter.h src/vehicles/spawn_command.h src/motion/pose_smoothing.h src/motion/engine_state.h src/audio/presentation_sweep.h | build
	python3 tools/build_audio_callback_hook.py --live

.PHONY: audio-live-fixture audio-live-windows-fixture
audio-live-fixture: build/test_audio_live
	./build/test_audio_live

build/test_audio_live: src/audio/audio_request_prototype.c src/audio/audio_completion_bridge.c src/audio/audio_callback_adapter.c src/audio/audio_callback_adapter.h src/audio/audio_completion_bridge.h src/audio/audio_request_prototype.h tests/test_audio_live.c tests/test_audio_callback_adapter.c src/audio/audio_live.h tests/native_audio_move_fixture.h tests/native_audio_role_gate_fixture.h tests/native_audio_quality_gate_fixture.h build/audio_live_hook.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -pthread src/audio/audio_request_prototype.c src/audio/audio_completion_bridge.c src/audio/audio_callback_adapter.c tests/test_audio_live.c -o $@

audio-live-windows-fixture: build/test_audio_live.exe

build/test_audio_live.obj: tests/test_audio_live.c tests/test_audio_callback_adapter.c src/audio/audio_live.h src/audio/audio_callback_adapter.h src/audio/audio_completion_bridge.h src/audio/audio_request_prototype.h tests/native_audio_move_fixture.h tests/native_audio_role_gate_fixture.h tests/native_audio_quality_gate_fixture.h build/audio_live_hook.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -c $< -o $@

build/test_audio_live.exe: build/audio_request_prototype.obj build/audio_completion_bridge.obj build/audio_callback_adapter.obj build/test_audio_live.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)

.PHONY: move-prototype
move-prototype: build/move_once.exe build/test_move_hook.exe

.PHONY: airbreak
airbreak: build/airbreak.exe build/test_move_hook.exe

.PHONY: spawn
spawn: build/spawn_once.exe

.PHONY: trainer
trainer: build/ForzaTrainer.exe

# Shared low-level game adapters; this executable has its own standalone entry
# point and ships independently of the multiplayer launcher/helper.
build/trainer_independent.h: tools/build_independent_trainer.py src/trainer/independent_hook.S src/trainer/independent_hook.c src/trainer/independent_native.h src/trainer/environment_native.h src/world/world_spawn_gate.h src/world/world_ai_cleanup.h | build
	python3 tools/build_independent_trainer.py

build/trainer_app.obj: src/trainer/trainer_entry.h src/trainer/independent_runtime.h src/trainer/independent_overlay.h build/trainer_independent.h build/spawn_once.obj
	clang $(CPPFLAGS) $(CFLAGS) -DFH6_TRAINER_APP -c src/vehicles/spawn_once.c -o $@

build/ForzaTrainer.exe: build/trainer_app.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:windows /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS) /usr/lib/wine/x86_64-windows/libuser32.a /usr/lib/wine/x86_64-windows/libws2_32.a /usr/lib/wine/x86_64-windows/libgdi32.a /usr/lib/wine/x86_64-windows/libshell32.a

build/spawn_hook.h: src/vehicles/spawn_hook.S src/vehicles/spawn_command.c src/vehicles/spawn_command.h src/motion/pose_smoothing.h src/motion/engine_state.h tools/build_spawn_hook.py | build
	python3 tools/build_spawn_hook.py

build/module_hook.h: src/map/native_map.h src/audio/audio_live.c src/audio/audio_live.h src/audio/audio_callback_adapter.c src/audio/audio_callback_adapter.h src/audio/audio_completion_bridge.c src/audio/audio_completion_bridge.h src/audio/audio_request_prototype.c src/audio/audio_request_prototype.h src/customization/car_spec.h src/vehicles/remote_model.c src/vehicles/remote_model.h src/audio/presentation_sweep.h src/vehicles/module_hook.S src/vehicles/spawn_command.c src/vehicles/spawn_command.h src/motion/pose_smoothing.h src/motion/engine_state.h tools/build_spawn_hook.py | build src/world/world_native.h src/world/world_spawn_gate.h src/world/world_ai_cleanup.h
	python3 tools/build_spawn_hook.py --module

build/spawn_once.obj: src/vehicles/spawn_once.c src/map/native_map.h src/map/native_map_entries.h src/session/server_spawn.h src/ui/player_tag.h src/ui/player_projection.h src/ui/player_tag_sample.h src/ui/frame_ui_host.h src/ui/frame_ui.h build/frame_renderer_blob.h src/audio/audio_native_entries.h src/audio/audio_live.h src/audio/audio_callback_adapter.h src/audio/audio_completion_bridge.h src/audio/audio_request_prototype.h src/customization/customization_network.h src/customization/car_spec.h src/session/chat_ui.h src/session/session_network.h src/session/session_wire.h src/vehicles/remote_model.h src/vehicles/module_route.h build/module_hook.h src/motion/pose_network.h src/motion/pose_wire.h src/vehicles/spawn_command.h src/motion/pose_smoothing.h src/motion/engine_state.h src/native/airbreak.c src/native/move_once.c src/native/native_probe.c src/native/integrity_guard.h src/native/air_control.h build/move_hook.h build/spawn_hook.h src/world/world_wire.h src/world/world_native.h src/world/world_spawn_gate.h src/world/world_ai_cleanup.h src/world/world_client.h src/world/world_runtime.h src/world/world_network.h tests/world_network_fixture.h
	clang $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/spawn_once.exe: build/spawn_once.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS) /usr/lib/wine/x86_64-windows/libuser32.a /usr/lib/wine/x86_64-windows/libws2_32.a /usr/lib/wine/x86_64-windows/libgdi32.a

build/airbreak.obj: src/native/airbreak.c src/native/move_once.c src/native/native_probe.c src/native/air_control.h src/native/integrity_guard.h build/move_hook.h
	clang $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/airbreak.exe: build/airbreak.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $< $(LIBS) /usr/lib/wine/x86_64-windows/libuser32.a

build/move_once.obj: src/native/move_once.c src/native/native_probe.c build/move_hook.h
	clang $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/move_once.exe: build/move_once.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $< $(LIBS) /usr/lib/wine/x86_64-windows/libuser32.a

build/move_hook.h: src/native/move_hook.S tools/build_move_hook.py | build
	python3 tools/build_move_hook.py

build/move_fixture_asm.obj: tests/move_fixture_asm.S | build
	clang --target=x86_64-w64-windows-gnu -c $< -o $@

build/test_move_hook.obj: tests/test_move_hook.c src/native/air_control.h build/move_hook.h
	clang $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/test_move_hook.exe: build/test_move_hook.obj build/move_fixture_asm.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)

build:
	mkdir -p build

build/%.obj: %.c src/native/native_probe.c | build
	clang $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/%.exe: build/%.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $< $(LIBS)

.PHONY: launcher
launcher: build/ForzaMultiplayer.exe build/spawn_once.exe build/launcher-starter.exe build/fh6-client.exe

.PHONY: chat-fixture
chat-fixture: build/chat_fixture.exe

build/chat_fixture.obj: tests/chat_fixture.c src/session/chat_ui.h src/ui/frame_ui_host.h src/ui/frame_ui.h build/frame_renderer_blob.h src/session/session_wire.h src/world/world_wire.h
	clang $(CPPFLAGS) $(CFLAGS) -Wno-unused-function -c $< -o $@

build/chat_fixture.exe: build/chat_fixture.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS) /usr/lib/wine/x86_64-windows/libuser32.a /usr/lib/wine/x86_64-windows/libgdi32.a

build/update_public_key.h: tools/prepare_update_key.py | build
	python3 tools/prepare_update_key.py

build/launcher-starter.obj: src/launcher/launcher_updater.c build/update_public_key.h
	clang $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/launcher-starter.exe: build/launcher-starter.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:windows /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS) /usr/lib/wine/x86_64-windows/libuser32.a /usr/lib/wine/x86_64-windows/libshell32.a /usr/lib/wine/x86_64-windows/libwinhttp.a /usr/lib/wine/x86_64-windows/libbcrypt.a

build/launcher.obj: src/launcher/launcher.c src/launcher/launcher_relay.h tests/launcher_tests.h src/motion/pose_wire.h src/session/session_wire.h src/world/world_wire.h | build
	clang $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/launcher_stack.obj: src/launcher/launcher_stack.S | build
	clang --target=x86_64-w64-windows-gnu -c $< -o $@

build/ForzaMultiplayer.exe: build/launcher.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:windows /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS) /usr/lib/wine/x86_64-windows/libuser32.a /usr/lib/wine/x86_64-windows/libws2_32.a /usr/lib/wine/x86_64-windows/libcomdlg32.a /usr/lib/wine/x86_64-windows/libshell32.a /usr/lib/wine/x86_64-windows/libgdi32.a

# Embedded compositor keeps the signed updater's existing two-file release ABI.
FRAME_LIBS = /usr/lib/wine/x86_64-windows/libuser32.a /usr/lib/wine/x86_64-windows/libdxgi.a /usr/lib/wine/x86_64-windows/libd3d12.a /usr/lib/wine/x86_64-windows/libd3dcompiler.a
MINHOOK_OBJECTS = build/mh_buffer.obj build/mh_hook.obj build/mh_trampoline.obj build/mh_hde64.obj
build/mh_%.obj: vendor/minhook/src/%.c $(wildcard vendor/minhook/src/*.h vendor/minhook/src/hde/*.h) | build
	clang $(CPPFLAGS) $(CFLAGS) -c $< -o $@
build/mh_hde64.obj: vendor/minhook/src/hde/hde64.c $(wildcard vendor/minhook/src/hde/*.h) | build
	clang $(CPPFLAGS) $(CFLAGS) -c $< -o $@
build/frame_renderer.obj: src/ui/frame_renderer.c src/ui/frame_ui.h src/ui/player_tag_sample.h src/ui/player_projection.h vendor/minhook/include/MinHook.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -c $< -o $@
build/frame-renderer.dll: build/frame_renderer.obj $(MINHOOK_OBJECTS) build/launcher_stack.obj
	lld-link /dll /entry:DllMain /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS) $(FRAME_LIBS)
build/frame_renderer_blob.h: build/frame-renderer.dll tools/build_frame_renderer.py vendor/minhook/LICENSE.txt
	python3 tools/build_frame_renderer.py

.PHONY: frame-fixture
frame-fixture: build/test_frame_renderer.exe
build/test_frame_renderer.obj: tests/test_frame_renderer.c src/session/chat_ui.h src/ui/frame_ui_host.h src/ui/frame_ui.h build/frame_renderer_blob.h src/world/world_wire.h
	clang $(CPPFLAGS) $(CFLAGS) -Wno-unused-function -c $< -o $@
build/test_frame_renderer.exe: build/test_frame_renderer.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS) $(FRAME_LIBS) /usr/lib/wine/x86_64-windows/libgdi32.a

build/frame_probe.obj: tools/native/frame_probe.c src/native/native_probe.c src/session/chat_ui.h src/ui/frame_ui_host.h src/ui/frame_ui.h build/frame_renderer_blob.h src/world/world_wire.h
	clang $(CPPFLAGS) $(CFLAGS) -Wno-unused-function -c $< -o $@
build/frame_probe.exe: build/frame_probe.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS) /usr/lib/wine/x86_64-windows/libuser32.a /usr/lib/wine/x86_64-windows/libgdi32.a

.PHONY: native-map-fixture
native-map-fixture: build/test_native_map build/test_native_map_captured
	./build/test_native_map
	./build/test_native_map_captured

build/test_native_map: tests/test_native_map.c src/map/native_map.h src/vehicles/spawn_command.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined $< -o $@

build/test_native_map_captured: tests/test_native_map.c src/map/native_map.h tests/native_map_capture_fixture.h src/vehicles/spawn_command.h | build
	clang $(LOCAL_INCLUDES) -D_GNU_SOURCE -DNATIVE_MAP_CAPTURED -std=c11 -O2 -Wall -Wextra -Werror $< -o $@

.PHONY: test
test:
	python3 -m unittest discover -s . -v

.PHONY: world-loading-fixture
world-loading-fixture: build/test_world_loading_gate
	./build/test_world_loading_gate

build/test_world_loading_gate: tests/test_world_loading_gate.c tools/native/world_loading_gate.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all $< -o $@

.PHONY: world-native-fixture
world-native-fixture: build/test_world_native
	./build/test_world_native

build/test_world_native: tests/test_world_spawn_gate.c tests/native_world_gate_hash_fixture.h src/world/world_native.h src/world/world_spawn_gate.h src/world/world_ai_cleanup.h src/world/world_wire.h tools/native/world_spawn_gate.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined -fno-sanitize-recover=all $< -o $@

# Trainer is shared by chat fixtures and the native helper.
build/spawn_once.obj: src/trainer/trainer_runtime.h src/trainer/trainer_ui.h
build/spawn_once.obj: tests/world_exit_fixture.h
build/spawn_once.obj: src/profiles/profile_session.h src/profiles/profile_state.h
build/chat_fixture.obj build/test_frame_renderer.obj build/frame_probe.obj: src/trainer/trainer_ui.h

build/money_hook.h: src/trainer/money_hook.S tools/build_money_hook.py | build
	python3 tools/build_money_hook.py
build/spawn_once.obj: src/trainer/environment_native.h
build/module_hook.h build/audio_live_hook.h build/test_world_native: src/trainer/environment_native.h

build/spawn_once.obj: src/trainer/environment_runtime.h

.PHONY: trainer-fixture
trainer-fixture: build/test_trainer_environment
	./build/test_trainer_environment

.PHONY: independent-trainer-fixture
independent-trainer-fixture: build/test_independent_trainer
	./build/test_independent_trainer

build/test_independent_trainer: tests/test_independent_trainer.c src/trainer/independent_native.h src/trainer/environment_native.h build/trainer_independent.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined $< -o $@
build/test_trainer_environment: tests/test_trainer_environment.c src/trainer/environment_native.h | build
	clang $(LOCAL_INCLUDES) -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined $< -o $@
build/money_fixture.obj: tests/money_fixture.S | build
	clang --target=x86_64-w64-windows-gnu -c $< -o $@
build/test_money_hook.obj: tests/test_money_hook.c build/money_hook.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -c $< -o $@
build/test_money_hook.exe: build/test_money_hook.obj build/money_fixture.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)

build/spawn_once.obj: src/trainer/profile_runtime.h src/trainer/profile_native.h
build/module_hook.h build/audio_live_hook.h build/test_world_native build/test_trainer_environment: src/trainer/profile_native.h

.PHONY: money-hook-fixture
money-hook-fixture: build/test_money_hook.exe

# Explicit native support modules replace the inherited experiment .c chain.
NATIVE_SUPPORT = src/native/process_support.h src/native/movement_support.h src/native/airbreak_support.h
NATIVE_FIXTURES = tests/native_move_fixture.h tests/native_airbreak_fixture.h
build/launcher.obj: src/launcher/server_status.h src/launcher/server_bookmarks.h src/launcher/server_browser.h src/launcher/server_credentials.h
build/spawn_once.obj build/trainer_app.obj: src/client/session_runtime.h src/client/entry_runtime.h src/client/diagnostic_runtime.h src/vehicles/vehicle_runtime.h src/audio/presentation_host.h tests/vehicle_lifecycle_fixture.h tests/vehicle_module_fixture.h
build/spawn_once.obj build/trainer_app.obj build/airbreak.obj build/move_once.obj: $(NATIVE_SUPPORT)
build/spawn_once.obj build/trainer_app.obj build/airbreak.obj build/move_once.obj: $(NATIVE_FIXTURES)
build/native_probe.obj build/test_native_probe.obj build/frame_probe.obj: src/native/process_support.h

# The diagnostic helper remains at its historical path for existing probes.
# This production helper excludes native synthetic fixtures and test headers.
.PHONY: client production research
client: build/fh6-client.exe
production: client build/launcher-ui.exe
research: spawn airbreak move-prototype
build/client.obj: src/client/client.c src/vehicles/vehicle_runtime.h $(wildcard src/*/*.h) $(NATIVE_SUPPORT) build/frame_renderer_blob.h build/module_hook.h build/move_hook.h build/spawn_hook.h
	clang $(CPPFLAGS) $(filter-out -Itests,$(CFLAGS)) -c $< -o $@
build/fh6-client.exe: build/client.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS) /usr/lib/wine/x86_64-windows/libuser32.a /usr/lib/wine/x86_64-windows/libws2_32.a /usr/lib/wine/x86_64-windows/libgdi32.a /usr/lib/wine/x86_64-windows/libshell32.a

# Authenticated host-side transport/control is shared by the production and research clients.
build/spawn_once.obj build/trainer_app.obj: src/session/auth_crypto.h src/session/auth_wire.h src/session/auth_transport.h src/session/dedicated_control.h
build/spawn_once.obj build/trainer_app.obj: src/accounts/account_wire.h src/accounts/account_view.h
build/spawn_once.obj build/trainer_app.obj build/client.obj: src/accounts/account_host.h src/accounts/account_shared.h build/account_native_blob.h

# Production launcher omits synthetic workers and compiled research self-tests.
build/launcher_production.obj: src/launcher/launcher_production.c src/launcher/launcher.c $(wildcard src/launcher/*.h) src/motion/pose_wire.h src/session/session_wire.h src/world/world_wire.h src/world/skid_wire.h src/world/skid_marks.h | build
	clang $(CPPFLAGS) $(filter-out -Itests,$(CFLAGS)) -c $< -o $@
build/launcher-ui.exe: build/launcher_production.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:windows /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS) /usr/lib/wine/x86_64-windows/libuser32.a /usr/lib/wine/x86_64-windows/libws2_32.a /usr/lib/wine/x86_64-windows/libcomdlg32.a /usr/lib/wine/x86_64-windows/libshell32.a /usr/lib/wine/x86_64-windows/libgdi32.a

.PHONY: launcher-production
launcher-production: build/launcher-ui.exe

# Local standalone server UI is independent of player/session ownership.
build/launcher.obj: src/launcher/local_hosting.h
build/spawn_once.obj build/trainer_app.obj: $(wildcard src/world/solo_spawn*.h)

# Resolve hostnames off the GUI thread; shared by production and research launchers.
build/launcher.obj: src/launcher/hostname_resolution.h

.PHONY: delivery-probe
delivery-probe:
	python3 tools/build_car_delivery_probe.py

# Post-proof native catalogue and Get In Car popup lifecycle regression.
build/test_garage_catalog_native.obj: tests/test_garage_catalog_native.c src/accounts/garage_catalog_native.h src/accounts/garage_delivery_popup_native.h src/accounts/account_bar_locator.h | build
	clang $(CPPFLAGS) $(CFLAGS) -Werror -Wno-unused-function -c $< -o $@
build/test_garage_catalog_native.exe: build/test_garage_catalog_native.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)

# Launcher-ticketed startup mode, independent of multiplayer sessions.
build/startup_native.obj: src/startup/startup_native.c src/startup/startup_shared.h src/startup/startup_flow_native.h src/startup/startup_flow_dispatch_native.h src/startup/startup_house_queue_native.h src/accounts/account_bar_locator.h src/native/process_support.h | build
	clang $(CPPFLAGS) $(filter-out -Itests,$(CFLAGS)) -c $< -o $@
build/startup-native.dll: build/startup_native.obj build/launcher_stack.obj
	lld-link /dll /entry:DllMain /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS)
build/startup_native_blob.h: build/startup-native.dll tools/build_startup_native.py
	python3 tools/build_startup_native.py
build/client.obj: build/startup_native_blob.h src/startup/startup_host.h src/startup/startup_title.h src/startup/startup_shared.h

build/preview_control.obj: tools/native/preview_control.c src/native/process_support.h | build
	clang $(CPPFLAGS) $(filter-out -Itests,$(CFLAGS)) -c $< -o $@
build/preview-control.exe: build/preview_control.obj build/launcher_stack.obj
	lld-link /entry:entry /subsystem:console /nodefaultlib /machine:x64 /out:$@ $^ $(LIBS) /usr/lib/wine/x86_64-windows/libuser32.a /usr/lib/wine/x86_64-windows/libshell32.a

# Live-proven launcher -> free-roam startup: isolated fixtures only; no FH6 access.
.PHONY: startup-native-check
startup-native-check:
	python3 tests/run_startup_intro_native.py
	python3 tests/run_startup_dispatch_native.py
	python3 tests/run_startup_house_queue_native.py
	python3 -m unittest discover -s tests -p test_launcher_fast_start.py -q
	python3 -m unittest discover -s tests -p test_launcher_process.py -q
