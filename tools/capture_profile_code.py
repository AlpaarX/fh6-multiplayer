#!/usr/bin/env python3
"""Capture fixed profile-related executable code only; never call or write native code."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import struct
import sys
import time

BASE = 0x140000000
BUILD = 'b8c18ec88ab3143da03c3bb9bd9d0761f23e00f809b1bd9d50cf07496e5d1ce5'
TIMESTAMP = 0x6ABA8552
IMAGE_SIZE = 0xB3C0000
# Recorded startup code anchors, not evidence of native unload/reload capability.
WINDOWS = (('initialize_caller', 0x2B91200, 256),
           ('add_user_caller', 0x2B7FD80, 192),
           ('folder_caller', 0x2BA6590, 160),
           ('save_sdk_thunks', 0x5E0E300, 128))
LIMIT = sum(size for _, _, size in WINDOWS)
ANCHORS = ((0x2B91297, bytes.fromhex('e87ed02703')),
           (0x2B7FDB3, bytes.fromhex('e868e52803')),
           (0x31CF327, bytes.fromhex('f30f104f24')))
THUNKS = {0x5E0E31A: 'initialize', 0x5E0E320: 'add_user',
          0x5E0E338: 'upload', 0x5E0E33E: 'upload_result',
          0x5E0E35C: 'uninitialize', 0x5E0E362: 'uninitialize_result'}
IATS = {0x639D038: 'upload', 0x639D030: 'upload_result',
        0x639D008: 'uninitialize', 0x639D000: 'uninitialize_result'}
MAX_SCAN = 112*1024*1024
PLANS = {'startup': WINDOWS,
         # Exact exception-function boundaries from the supported disk .pdata;
         # call sites were recovered by the named-thunk runtime scan.
         'lifecycle': (('upload_function', 0x2B821F0, 3928),
                       ('upload_result_function', 0x2B9C810, 4075),
                       ('uninitialize_function', 0x2BB0F60, 1105)),
         'economy': (('credit_getter', 0x5F3380, 50),
                     ('credit_setter', 0xE23050, 49))}
PLANS['lifecycle_callers'] = PLANS['lifecycle']
PLANS['transition_callers'] = (('caller_2b558c0', 0x2B558C0, 4622),
                               ('caller_2b838f0', 0x2B838F0, 31),
                               ('caller_2b9e1a0', 0x2B9E1A0, 1099),
                               ('caller_2ba3ce0', 0x2BA3CE0, 575),
                               ('leaf_2b3eb50', 0x2B3EB50, 10))
PLANS['reset_helpers'] = (('caller_2ba60c0', 0x2BA60C0, 532),
                         ('caller_35345d0', 0x35345D0, 36),
                         ('leaf_context_3534d60', 0x3534D60, 64),
                         ('caller_2b45770', 0x2B45770, 288),
                         ('caller_2b8efb0', 0x2B8EFB0, 737))
PLANS['async_support'] = (('helper_5eac0a4', 0x5EAC0A4, 93),
                          ('helper_5eac104', 0x5EAC104, 108),
                          ('helper_5eaad98', 0x5EAAD98, 120),
                          ('helper_5eaab9c', 0x5EAAB9C, 92))
PLANS['profile_type_methods'] = (('profile_slot_0', 0x919C60, 52),
                                ('profile_slot_7', 0x92A240, 599),
                                ('profile_destructor', 0x917430, 1181),
                                ('profile_constructor', 0x90E370, 1593),
                                ('profile_manager_load', 0xA03430, 1105))
PLANS['profile_owner'] = PLANS['profile_type_methods']
PLANS['profile_manager'] = (('manager_9f7030', 0x9F7030, 489),
                            ('manager_9f78e0', 0x9F78E0, 466),
                            ('manager_9fa580', 0x9FA580, 660),
                            ('profile_load_9246c0', 0x9246C0, 1677),
                            ('profile_load_91af80', 0x91AF80, 191))
PLANS['profile_service_root'] = (('service_getter_38b9cc0', 0x38B9CC0, 71),
                                ('manager_singleton_getter', 0xA03F80, 8))
PLANS['profile_locator'] = (('facade_select_a00640', 0xA00640, 17),
                            ('facade_first_a01470', 0xA01470, 25),
                            ('facade_second_a01fd0', 0xA01FD0, 36))
PLANS['world_fracture'] = (('fracture', 0xA99460, 0xFE1),
                           ('update_caller', 0xAA93C0, 0xCDC),
                           ('queued_caller', 0xAAC1A0, 0x5AF),
                           ('removal', 0xAA43C0, 0x3A9))
PLANS['world_routes'] = (('simulation_queued_route', 0x973820, 12),
                         ('update_owner', 0xAA8890, 0x4DA))
PLANS['economy_callers'] = tuple((f'caller_{begin:x}', begin, end-begin) for begin, end in (
    (0x15BD3E0, 0x15BD8B1), (0x15BF030, 0x15BF191), (0x199A410, 0x199AA1F),
    (0x199BDA0, 0x199C3A1), (0x199C3B0, 0x199C666), (0x199F8F0, 0x199FA3D),
    (0x19A10E0, 0x19A15B0), (0x19A2B70, 0x19A2F89), (0x19A61A0, 0x19A6BB1),
    (0x2981040, 0x2981598), (0x2C17820, 0x2C17B6F), (0x35238D0, 0x3523A5E),
    (0x3527200, 0x352752C), (0x3528410, 0x3528AB0), (0x5069DB0, 0x506A3EC),
    (0x5310550, 0x5310747)))
PLANS['economy_chained_parents'] = tuple(value for value in PLANS['economy_callers']
                                        if value[1] in (0x15BF030, 0x35238D0))
PLANS['economy_ownership'] = tuple((f'helper_{begin:x}', begin, end-begin) for begin, end in (
    (0x4E804B0, 0x4E804F2), (0x4E80500, 0x4E80557), (0x9A3020, 0x9A307B),
    (0x9A2CB0, 0x9A2E41), (0x20F97B0, 0x20F997E), (0x215D2C0, 0x215D30F),
    (0x4EA1A10, 0x4EA1A75)))
PLANS['economy_transaction_helpers'] = (('helper_e22180', 0xE22180, 125),
                                        ('helper_e14b10', 0xE14B10, 219),
                                        ('helper_3d7aaa0', 0x3D7AAA0, 33),
                                        ('helper_3a4ff20', 0x3A4FF20, 729),
                                        ('state_fields_e22d50', 0xE22D50, 12))
PLANS['marketplace_callbacks'] = (('accept_4cb9040', 0x4CB9040, 14),
                                  ('cancel_5073ce0', 0x5073CE0, 14),
                                  ('state_5073db0', 0x5073DB0, 23),
                                  ('state_5073e90', 0x5073E90, 22),
                                  ('helper_4ea1a80', 0x4EA1A80, 233),
                                  ('helper_4ea2900', 0x4EA2900, 327))
PLANS['marketplace_owner'] = (('marketplace_gate_5069db0', 0x5069DB0, 0x63C),)
PLANS['marketplace_owner_callback'] = (('callback_5073bc0', 0x5073BC0, 151),
                                       ('owner_field_9a4330', 0x9A4330, 7))
PLANS['server_garage_bindings'] = ()
PLANS['server_garage_record_contracts'] = ()
PLANS['server_garage_record_labels'] = ()
PLANS['server_garage_group_item_construction'] = ()
PLANS['server_garage_group_item_callers'] = ()
PLANS['server_garage_group_item_type'] = (('group_item_type_getter_context',0x414FCA0,32),)
PLANS['server_garage_group_item_constructor'] = (
    ('indexed_enum_item_constructor',0x414B700,87),('enum_item_base_constructor',0x41476F0,178),
    ('indexed_enum_item_type',0x4143EC0,517))
PLANS['server_garage_group_item_initialize'] = (('enum_item_initialize',0x4158D70,401),)
PLANS['server_garage_filter_primitives'] = (
    ('native_groups_rebuild',0x4D8EEB0,974),('native_groups_update',0x4D8ED30,379),
    ('native_display_append',0x30AD6B0,235),('native_row_group_set',0x4129B30,328))
PLANS['server_garage_filter_selection_bounds'] = (('selected_index_to_group',0x4D69730,109),)
PLANS['server_garage_filter_group_flag'] = (('row_selected_group_flag',0x4126EA0,136),)
PLANS['server_garage_filter_collection_property'] = (('collection_setter_property_context',0x4DAA1A0,64),)
PLANS['server_garage_scene_types'] = ()
PLANS['server_garage_scene_type_registration'] = (('flow_car_select_buy_type',0x391FA20,341),
    ('flow_car_select_garage_type',0x3920A40,364),('flow_car_select_garage_pause_type',0x3920D50,411),
    ('ui_car_select_garage_type',0x4DB8CA0,510))
PLANS['server_garage_flow_factories'] = (('pause_garage_scene_factory',0x38F6010,98),
    ('garage_scene_factory',0x38F5F30,98),('garage_ui_type_thunk_context',0x4DC1CF0,64))
PLANS['server_garage_factory_dispatch'] = (('scene_factory_dispatch',0x4DD0EB0,174),
    ('scene_factory_base_method_context',0x4DCE6A0,32))
PLANS['server_garage_collection_access'] = ()
PLANS['server_garage_page_callbacks'] = (('page_selection_callback_registration',0x4E9E1E0,118),
    ('base_selection_page_constructor',0x4E687E0,217),('observable_collection_constructor',0x3CDBB00,54))
PLANS['server_garage_collection_setters'] = (('display_collection_factory',0x4D530C0,207),
    ('display_collection_setter',0x4DB2BC0,185),('display_collection_setter_alt',0x4DB2E50,165),
    ('selection_callback_storage',0x4E9E260,619),('generic_scene_page_constructor',0x4E68530,688))
PLANS['server_garage_page_registration'] = (('page_registry_first_context',0x3FD1490,64),
    ('page_registry_second',0x3FD1BC0,351),('page_subscription_registration',0x4EB4160,133),
    ('page_user_profile_property',0x4EB14E0,261))
PLANS['server_garage_concrete_constructor'] = (('garage_page_constructor',0x4DBC170,213),)
PLANS['server_garage_collection_type_contexts'] = (
    ('display_type_getter_context',0x4D689C0,32),
    ('groups_type_getter_context',0x4CF64D0,32),
    ('item_type_getter_context',0x411D720,32),
    ('source_type_getter_context',0x302ED60,32),
    ('display_collection_interface_context',0x30B3C50,32))
PLANS['server_garage_collection_types'] = (
    ('display_collection_type_context',0x30CFC50,32),
    ('group_collection_type',0x486ED0,518),
    ('garage_item_type',0x41164E0,488),
    ('source_collection_type',0x3023750,515))
PLANS['server_garage_source_callback'] = (
    # Three contiguous .pdata regions; latter two CHAININFO records point
    # to the same 4DA4CB0 prologue entry (21+87+98 bytes).
    ('source_callback_invoke',0x4DA4CB0,206),
    ('source_callback_copy_context',0x4DA0FD0,32),
    ('display_collection_type',0x30A20D0,523))
PLANS['server_garage_display_interface'] = (
    ('display_interface_00',0x30AD640,106),('display_interface_08_context',0x4D4B10,32),
    ('display_interface_10',0x30AF0E0,76),('display_interface_18',0x30C47B0,101),
    ('display_interface_20',0x30B7960,69),('display_interface_28',0x30B85D0,86),
    ('display_interface_30_context',0x4E5C70,32),('display_interface_38',0x4DAC00,43),
    ('display_interface_40',0x30CACD0,86),('display_interface_48_context',0x4EB450,32),
    ('display_interface_50_context',0x4EB55C,32))
PLANS['server_garage_row_model_access'] = (
    ('record_named_integer',0x30B3B70,216),('record_named_boolean',0x30B3440,218),
    ('display_clear',0x30AEDA0,142),('display_insert',0x30B8630,415))
PLANS['server_garage_list_population'] = (
    ('garage_list_refresh_candidate',0x4D9B5F0,714),('separator_base_constructor',0x3B387E0,54),
    ('selected_item_set',0x4DB46D0,185),('group_change_notify_candidate',0x4D8E740,267))
PLANS['server_garage_list_rebuild'] = (
    ('collection_replacement_candidate',0x4D80F80,160),('other_page_collection_activation',0x4D84FA0,984),
    ('other_page_group_field_activation',0x4D84720,2170),('group_option_context',0x4D94470,51),
    ('selection_refresh_candidate',0x4D8EEB0,974))
PLANS['server_garage_collection_change'] = (('selected_record_change_callback_candidate',0x4D7ADD0,369),)
PLANS['server_garage_group_dispatch'] = (
    ('garage_slot_5a8',0x4DC1FB0,165),('garage_slot_5b0',0x4D81380,914),
    ('garage_slot_5b8',0x4D94610,46),('garage_slot_5c0_context',0x4D6C910,32),
    ('garage_slot_5d8',0x4D6CAE0,587),('garage_slot_5e0',0x4D94D10,137))
PLANS['server_garage_group_apply'] = (
    ('garage_group_dispatch_body',0x4D94640,294),('garage_group_callback',0x4DA31A0,152),
    ('group_field_writer',0x4D9F4E0,926))
PLANS['server_garage_record_property_registration'] = (
    ('model_id_property_registration',0x41331C0,187),
    ('fake_record_property_registration',0x4132DB0,252))
PLANS['server_garage_virtual_methods'] = (('garage_method_418',0x4DC59B0,44),
    ('garage_method_440',0x4DC85D0,1031),('garage_method_4b0',0x4DC7510,32),
    ('garage_method_578',0x4DC2F90,334),('garage_method_580',0x4DD4470,164),
    ('garage_method_588',0x4DC9010,3143),('garage_method_590_context',0x4DCB400,32),
    ('garage_method_5c8',0x4DC8020,908))
PLANS['server_garage_page_lifecycle'] = (('base_method_4b0',0x4D85380,2271),
    ('base_method_440',0x4D87360,555),('garage_filter_setter',0x4D978A0,368),
    ('group_collection_update',0x4D9D620,2410))
PLANS['server_garage_base_activation'] = (('generic_page_activation',0x4E8DD80,962),
    ('page_input_binding',0x301B510,131),('page_input_binding_alt',0x301BFD0,461))
PLANS['server_garage_lifecycle_followups'] = (
    # Exact supported garage/base vtable slots following activation (+4B0).
    # Complete unchained .pdata bounds; roles remain unproven until captured.
    ('page_method_4b8',0x4D8B920,105),('page_method_4c0',0x4D8AEC0,42),
    ('page_method_4c8',0x4E9FE50,69))
PLANS['server_garage_lifecycle_base_followups'] = (
    # Direct base calls proved by server_garage_lifecycle_followups capture.
    # Complete .pdata functions; no CHAININFO (4E93A50 has an EH handler).
    ('generic_page_method_4b8_base',0x4E94170,317),
    ('generic_page_method_4c0_base',0x4E93A50,234))
PLANS['server_garage_subscription_clear'] = (
    # Page+470 tailcall from explicit deactivation 4E93A50. Complete .pdata.
    ('page_subscription_clear',0x2FC8140,105),)
PLANS['server_garage_subscription_registry_clear'] = (
    # Direct registry/owner cleanup callees observed in 2FC8140.
    ('page_registry_owner_clear',0x4082250,247),
    ('page_owner_entries_clear',0x2FC9750,20))
PLANS['server_garage_crash_read20_context'] = (
    # Actual FHE21 ACCESS_VIOLATION_READ address20 / stack RVA3C85F20.
    # No .pdata entry covers this RVA: previous region ends3C85F1D,
    # next registered function starts3C85F40. Capture only this32-byte gap;
    # instruction/function boundaries and value type remain to be established.
    ('crash_read20_leaf_context',0x3C85F20,32),)
PLANS['server_garage_expiry_fault_caller'] = (
    # Observer proved return3C1CC0F at stack[0] for NULL receiver3C85F20.
    # This exact .pdata region contains that call site; do not infer callers
    # or object type until its runtime instructions are decoded.
    ('expiry_fault_caller_region',0x3C1CBD0,76),)
PLANS['server_native_purchase_buy_methods'] = (
    # Exact CarSelectBuy vtable overrides from saved garage/buy metadata.
    # .pdata regions bound each read; roles/whole-function extent require
    # runtime disassembly. These are NOT established purchase/delivery APIs.
    ('buy_page_method_588',0x4DC8C50,109),
    ('buy_page_method_590',0x4DCB3D0,44),
    ('buy_page_method_578',0x4DC24E0,309),
    ('buy_page_method_580',0x4DD4010,164),
    ('buy_page_activation_4b0',0x4DC70C0,480))
PLANS['server_native_purchase_buy_dispatch'] = (
    # Shared CarSelect accept virtual+5A0 and direct Buy+588 integer callee.
    # Reads are exact .pdata regions; no mutation API is inferred from names.
    ('car_select_accept_5a0',0x4D7D4E0,163),
    ('buy_selected_id_target',0x4DCC280,408))
PLANS['server_native_purchase_color_flow'] = (
    # CarColorSelect type thunk4D688B0 has one fixed primary-vtable xref:
    #7031328. These are its exact input/activation/deactivation slot targets.
    # Read .pdata regions only; semantic commit role remains unproven.
    ('color_page_input_440',0x4D86CA0,1389),
    ('color_page_activation_4b0',0x4D83960,877),
    ('color_page_deactivation_4c0',0x4D8A8B0,199))
PLANS['server_native_purchase_color_accept'] = (
    # Direct callees from CarColorSelect input4D86CA0; inspect after color
    # scene has been entered because unused protected functions may be encrypted.
    ('color_accept_target',0x4D99000,909),
    ('color_affordability_predicate',0x4D60D80,60))
PLANS['server_native_purchase_color_callbacks'] = (
    # Exact std::function vtables identified through named CarColorSelect RTTI.
    ('color_initialize_input_1_and_3',0x4DA3930,20),
    ('color_initialize_input_2',0x4DA5220,20),
    ('color_initialize_input_4',0x4DA57C0,125),
    ('color_initialize_input_5',0x4DA5AB0,205),
    ('color_purchase_lambda_1',0x4DA3130,50),
    ('color_purchase_lambda_2',0x4DA5240,50),
    ('color_purchase_lambda_3',0x4DA56D0,50),
    ('color_purchase_lambda_4',0x4DA5A50,50),
    ('color_purchase_lambda_5',0x4DA5DD0,50))

# Exact .pdata regions reached by the captured CarColorSelect input/callbacks.
PLANS['server_native_purchase_commit_flow'] = (
    ('color_primary_input_target',0x4D87590,1577),
    ('color_secondary_input_target',0x4D6B4D0,1208),
    ('color_purchase_callback_target',0x4D8DD10,148))

# Exact named OnPurchaseCar nested std::function invoke targets. Bounded leaf
# windows include targets omitted from .pdata (adjacent folded wrappers).
PLANS['server_native_purchase_confirm_callbacks'] = (
    ('color_confirm_nested_1',0x4DA25C0,59),
    ('color_confirm_nested_4',0x4DA2600,59),
    ('color_confirm_nested_2',0x4DA2740,119),
    ('color_confirm_nested_3_and_5',0x4DA27C0,119))

PLANS['server_native_purchase_local_boundary'] = (
    ('color_confirm_action_kind',0x4D60430,508),
    ('color_confirm_alternate_action',0x4D60630,1120),
    ('color_confirm_metadata_action',0x3A40820,1304))
PLANS['server_native_purchase_color_property_callers'] = ()
PLANS['server_native_purchase_free_confirm_callback'] = (
    ('color_free_confirm_outer',0x4DA3310,50),)
PLANS['server_native_purchase_price_getters'] = (
    ('color_credit_price_getter',0x4D6D7F0,151),
    ('color_alternate_price_getter',0x4D6DB50,151))
PLANS['server_native_purchase_price_registrations'] = ()
PLANS['server_native_purchase_input_registration'] = ()
PLANS['server_native_purchase_confirmation_helpers'] = (
    ('color_credit_token_popup_helper',0x4EA2A50,322),
    ('color_credit_popup_helper',0x4EA2BA0,218),
    ('color_other_credit_token_popup_helper',0x3A51170,2899))
PLANS['server_native_purchase_popup_contract'] = (
    ('native_localized_text_lookup',0x1821800,169),
    ('native_popup_text_wrapper',0x4B8D30,71),
    ('native_credit_popup_builder',0x3A525F0,1993),
    ('native_confirm_functor_copy_move',0x4DA1620,32),
    ('page_primary_input_binding',0x301BA60,160))
PLANS['server_native_purchase_popup_functor_metadata'] = (
    ('native_confirm_functor_target_type',0x4DA6EB0,16),
    ('native_confirm_functor_target_address',0x42CA60,16))
PLANS['server_native_purchase_original_price_getters'] = (
    ('color_original_credit_price_getter',0x4D70270,151),
    ('color_original_token_price_getter',0x4D70310,151))
PLANS['server_native_purchase_original_price_registrations'] = ()
PLANS['server_native_purchase_browser_price_properties'] = ()
PLANS['server_native_purchase_browser_price_getters'] = (
    ('record_car_credit_cost_getter',0x411E9C0,157),
    ('record_original_credit_cost_getter',0x41213B0,157))
PLANS['server_garage_subscription_key'] = (('page_event_key_constructor',0x4019060,134),
    ('page_event_subscribe',0x2FC77F0,139))
PLANS['server_garage_subscription_hash'] = (('page_event_hash',0x4019020,50),
    ('page_event_subscription_wrapper',0x2FC7910,357))
PLANS['server_garage_live_page_types'] = tuple((f'live_page_type_getter_{rva:x}',rva,32)
    for rva in (0x4C64DB0,0x4E30E80,0x4EFE2B0,0x4FBAA10,0x4FBAA90,
                0x4FF5F60,0x4FF5FC0,0x50644F0))
PLANS['server_garage_live_page_type_names'] = tuple((f'live_page_type_{rva:x}',rva,size)
    for rva,size in ((0x4C59960,487),(0x4E21DC0,487),(0x4FB0FD0,499),
                    (0x4FB2120,498),(0x4FD37D0,498),(0x4FD43F0,499),(0x505AA10,529)))
PLANS['server_garage_remaining_page_type'] = (('remaining_page_type_context',0x4FCCA40,96),)
PLANS['server_garage_properties'] = (('garage_remove_car',0x9B0D10,2950),
    ('car_items_registration',0x41DA010,252),('buy_scene_registration',0x4DD3BF0,252))
PLANS['server_garage_property_getters'] = (('car_items_getter',0x41C0B30,175),
    ('buy_scene_getter',0x4DC2230,152),('car_items_owner_type_context',0x41BF1F0,64),
    ('buy_scene_owner_type_context',0x4DC1C80,64))
PLANS['server_garage_owner_types'] = (('inworld_car_select_type',0x41AF570,519),
    ('car_select_page_type',0x4DB7E70,487))
PLANS['server_garage_property_owners'] = (('car_items_property_registration',0x41CA1F0,561),
    ('buy_scene_property_registration',0x4DD26F0,318),('car_select_base_type_thunk_context',0x4D68980,64))
PLANS['server_garage_page_construction'] = (('car_select_page_factory',0x4DB6480,81),
    ('car_select_page_base_registration',0x4DA8540,29),('car_select_base_type',0x4D4CC30,488))
PLANS['server_garage_collection_registration'] = (('car_select_page_constructor',0x4DBBA30,194),
    ('car_select_base_property_registration',0x4D91B80,1422),('car_select_parent_type_thunk_context',0x4E80700,64))
PLANS['server_garage_base_properties'] = tuple((f'property_registration_{rva:x}',rva,size)
    for rva,size in ((0x4DB1150,252),(0x4DABA60,252),(0x4DAB020,261),
    (0x4DB0240,252),(0x4DB1350,261),(0x4DAB560,261),(0x4DA9940,261),
    (0x4DAFC80,261),(0x4DAF950,261),(0x4DAAE10,252),(0x4DB1570,261),
    (0x4DAB230,261),(0x4DAF400,261),(0x4DAF620,261)))
PLANS['server_garage_collection_getters'] = (('collection_getter',0x4D6E250,178),
    ('groups_getter',0x4D6EA00,178),('selected_item_getter',0x4D70F20,178),
    ('selected_item_setter',0x4D96DB0,70),('base_car_select_constructor',0x4D566C0,1017))
PLANS['economy_profile_methods'] = tuple((f'profile_method_{begin:x}', begin, end-begin)
                                        for begin, end in (
    (0x9A2CB0, 0x9A2E41), (0x9A2E50, 0x9A3019), (0x9A3020, 0x9A307B),
    (0x9A3080, 0x9A30B8), (0x9A30F0, 0x9A3179), (0x9A3180, 0x9A33D8),
    (0x9A33E0, 0x9A3456), (0x9A3460, 0x9A393C), (0x9A3940, 0x9A39C9),
    (0x9A39D0, 0x9A3A19), (0x9A3A20, 0x9A3C03), (0x9A3C20, 0x9A3CAC),
    (0x9A3CF0, 0x9A3E0E), (0x9A3E10, 0x9A413C), (0x9A4150, 0x9A4324),
    (0x9A4340, 0x9A45ED)))
PLANS['profile_manager_methods'] = tuple((f'method_{begin:x}', begin, end-begin)
                                        for begin, end in (
    (0x9FBD40, 0x9FBD74), (0x9FD8F0, 0x9FD9A6), (0x9FDDA0, 0x9FDE49),
    (0x9FEF40, 0x9FEFAE), (0x9FF020, 0x9FF071), (0xA00490, 0xA004AA),
    (0xA006D0, 0xA00754), (0xA00760, 0xA007EE), (0xA00A30, 0xA00A56),
    (0xA00A60, 0xA00A86), (0xA00AC0, 0xA00B25), (0xA00B40, 0xA00B84),
    (0xA00BC0, 0xA00C8D), (0xA01390, 0xA013B3), (0xA013C0, 0xA013E3),
    (0xA02000, 0xA0201B), (0xA032C0, 0xA0331B), (0xA03330, 0xA03373),
    (0xA03380, 0xA033B1), (0xA03430, 0xA03881), (0xA04230, 0xA0424C),
    (0xA04250, 0xA0427B), (0xA042B0, 0xA042EF), (0xA04DB0, 0xA04F28),
    (0xA04F30, 0xA04F58), (0xA07EF0, 0xA0807B), (0xA09F30, 0xA09FAF),
    (0xA0B2F0, 0xA0B395))) + tuple((f'leaf_context_{rva:x}', rva, 64) for rva in (
    0x430050, 0x6CDC20, 0x9FDD90, 0x9FF130, 0xA00620, 0xA00A20, 0xA00A90,
    0xA00AA0, 0xA00B90, 0xA01490, 0xA014A0, 0xA014E0, 0xA014F0, 0xA01570,
    0xA01680, 0xA01690, 0xA019F0, 0xA01DA0, 0xA03320, 0xA033E0, 0xA033F0,
    0xA03FF0, 0xA04000, 0xA04050, 0xA04190, 0xA041A0, 0xA041B0, 0xA041D0,
    0xA041F0, 0xA04200, 0xA04210, 0xA04220, 0xA04480, 0xA083E0, 0xA087F0,
    0xA09E70, 0xA09EA0, 0xA09EB0, 0xA09F10, 0xA09F20, 0xA09FB0, 0xA0A870))
# The secondary table is installed at manager+8 by the captured constructors.
# Its dispatch targets have no registered .pdata bounds: capture context only,
# without claiming a complete function or equating them with primary-table slots.
PLANS['profile_transition_dispatch'] = (
    ('secondary_slot_118_context', 0x177F780, 64),
    ('secondary_slot_128_context', 0x177F650, 64),
    ('load_result_a06940', 0xA06940, 820),
    ('load_notification_a06c80', 0xA06C80, 324),
    ('callback_builder_9f9240', 0x9F9240, 347))
PLANS['profile_reset'] = (('profile_reset_9ff020', 0x9FF020, 81),)
# Selected manager secondary-table overrides and load-callback dispatch contexts.
# Context windows have no registered unwind bounds and may contain thunks only.
PLANS['profile_owner_events'] = (
    ('secondary_68_context', 0xA0B250, 32),
    ('secondary_70_context', 0xA06240, 32),
    ('secondary_78_a06670', 0xA06670, 386),
    ('secondary_80_context', 0xA06230, 32),
    ('secondary_1e8_9fe6e0', 0x9FE6E0, 84),
    ('secondary_1f0_9fe7e0', 0x9FE7E0, 51),
    ('load_callback_10_context', 0xA0B7C0, 64),
    ('load_callback_08_context', 0xA0B850, 64),
    ('load_callback_18_context', 0xA0B8C0, 64))
PLANS['profile_load_completion'] = (
    ('load_callback_target_9fb650', 0x9FB650, 354),
    ('callback_state_constructor_981b80', 0x981B80, 131),
    ('base_owner_start_177e8d0', 0x177E8D0, 257))
PLANS['profile_owner_control'] = (
    ('secondary_owner_method_a022f0', 0xA022F0, 125),
    ('owner_argument_method_a09fc0', 0xA09FC0, 773),
    ('owner_change_target_9fda10', 0x9FDA10, 445))
PLANS['profile_owner_barriers'] = (
    ('owner_method_9299e0', 0x9299E0, 2117),
    ('owner_status_92a230_context', 0x92A230, 32),
    ('owner_event_92aee0', 0x92AEE0, 580),
    ('state_notify_163af40', 0x163AF40, 454),
    ('callback_fallback_97cc40', 0x97CC40, 388))
PLANS['profile_facade_lifecycle'] = (
    ('facade_slot_00_a0a880', 0xA0A880, 70),
    ('facade_method_a08400', 0xA08400, 79),
    ('facade_slot_18_context', 0xA08AB0, 32),
    ('facade_slot_20_context', 0xA06DE0, 32),
    ('facade_method_9fc380', 0x9FC380, 1038),
    ('facade_slot_30_context', 0xA07B50, 64),
    ('facade_slot_38_context', 0xA01790, 64),
    ('facade_method_a08450', 0xA08450, 81),
    ('facade_method_a00520', 0xA00520, 163),
    ('facade_slot_88_context', 0xA005D0, 32),
    ('facade_method_9fcdb0', 0x9FCDB0, 1735),
    ('facade_method_9fccd0', 0x9FCCD0, 213))
PLANS['profile_facade_remove'] = (
    ('facade_remove_target_a07ac0', 0xA07AC0, 139),
    ('facade_list_method_9fd480', 0x9FD480, 359),
    ('manager_owner_setup_a038d0', 0xA038D0, 668),
    ('facade_update_a03b70', 0xA03B70, 1033))
PLANS['profile_facade_remove_tail'] = (('facade_remove_tail_a07c40', 0xA07C40, 455),)
PLANS['profile_facade_remove_callbacks'] = (
    ('facade_list_erase_a079e0', 0xA079E0, 100),
    ('facade_remove_callback_a07a50', 0xA07A50, 111),
    ('facade_after_remove_a07390', 0xA07390, 349))
PLANS['profile_unregister'] = (
    ('secondary_registry_remove_16a7c00_context', 0x16A7C00, 64),
    ('manager_unregister_2ce4470', 0x2CE4470, 513),
    ('notification_service_getter_3525c00', 0x3525C00, 272))
PLANS['profile_remove_notification'] = (
    ('notification_release_9517f0', 0x9517F0, 81),
    ('notification_slot_08_context', 0x4314A0, 64),
    ('notification_slot_10_context', 0x42E610, 32),
    ('notification_slot_18_468b50', 0x468B50, 48),
    ('notification_slot_20_context', 0x431C90, 32))
PLANS['profile_unregister_dispatch'] = (
    ('secondary_registry_remove_1635030', 0x1635030, 33),
    ('manager_component_unregister_2cd3250', 0x2CD3250, 143),
    ('manager_owner_release_299bb50', 0x299BB50, 73),
    ('notification_dispatch_3526300', 0x3526300, 593))
PLANS['profile_notification_routes'] = (
    ('notification_slot_08_3526f30', 0x3526F30, 112),
    ('notification_slot_10_3526b60', 0x3526B60, 388),
    ('notification_slot_18_35282a0', 0x35282A0, 356),
    ('notification_slot_28_3524990', 0x3524990, 133),
    ('notification_slot_30_3528220', 0x3528220, 123))
PLANS['profile_notification_consumers'] = (
    ('notification_deliver_3524a20', 0x3524A20, 787),
    ('notification_register_3525460', 0x3525460, 768),
    ('notification_listener_builder_353adb0', 0x353ADB0, 398))
PLANS['profile_facade_owner'] = PLANS['profile_locator']
PLANS['profile_facade_construction'] = (
    ('facade_construct_9f99c0', 0x9F99C0, 555),
    ('facade_destruct_9fbd80', 0x9FBD80, 321))
PLANS['profile_facade_listener'] = (
    ('listener_invoke_353cd30', 0x353CD30, 153),
    ('facade_listener_a06290', 0xA06290, 295),
    ('facade_interface_context_9fb7e4', 0x9FB7E4, 40),
    ('facade_retained_release_9fefe0', 0x9FEFE0, 54))
PLANS['profile_notification_pump'] = (('notification_pump_3526b60', 0x3526B60, 388),)
PLANS['profile_removal_subscriptions'] = PLANS['profile_notification_consumers']
PLANS['profile_removal_owners'] = (
    ('manager_listener_setup_2ce2ac0', 0x2CE2AC0, 1211),
    ('manager_listener_remove_2cce240', 0x2CCE240, 656),
    ('other_listener_setup_4b0b2c0', 0x4B0B2C0, 448),
    ('other_listener_remove_4b0bda0', 0x4B0BDA0, 347),
    ('facade_event_sender_a045a0', 0xA045A0, 802),
    ('facade_event_sender_a07580', 0xA07580, 1114))
PLANS['profile_removal_listener_types'] = (
    ('manager_listener_owner_eb19c0', 0xEB19C0, 8388),
    ('manager_listener_destroy_2cce9d0', 0x2CCE9D0, 52),
    ('other_listener_callback_4b143e0_context', 0x4B143E0, 64))
PLANS['profile_manager_removal_consumer'] = (('manager_event_consumer_2ce4710', 0x2CE4710, 2185),)
PLANS['profile_manager_service_factory'] = (('manager_service_factory_eb9b20', 0xEB9B20, 61),)
PLANS['profile_manager_service_type'] = (('manager_service_construct_2ccdd20', 0x2CCDD20, 556),)
PLANS['profile_unregister_cleanup'] = (
    ('linked_owner_cleanup_2adeda0', 0x2ADEDA0, 236),
    ('linked_owner_getter_2aafa60_context', 0x2AAFA60, 32),
    ('linked_owner_setter_2acbee0_context', 0x2ACBEE0, 32),
    ('registry_erase_1620170', 0x1620170, 260),
    ('registry_unlink_1634550', 0x1634550, 313),
    ('manager_component_construct_2ccdf50', 0x2CCDF50, 71))
PLANS['profile_owner_adapter_type'] = (
    ('owner_adapter_construct_916900', 0x916900, 273),
    ('component_cleanup_gate_1714660_context', 0x1714660, 32))
PLANS['profile_owner_adapter_cleanup'] = (
    ('owner_adapter_slot_2b8_2a1acb0', 0x2A1ACB0, 102),
    ('owner_adapter_delete_919d50', 0x919D50, 286))
PLANS['profile_owner_stop_task'] = (
    ('owner_stop_submit_92f070', 0x92F070, 46),
    ('task_wait_candidate_4912620', 0x4912620, 59),
    ('task_holder_init_4910fe0', 0x4910FE0, 89),
    ('task_holder_cleanup_4472f0', 0x4472F0, 115))
PLANS['profile_owner_stop_submit'] = (
    ('owner_operation_submit_2a2d750', 0x2A2D750, 126),
    ('task_holder_assign_89eeb0', 0x89EEB0, 172),
    ('task_holder_copy_89b850', 0x89B850, 143))
PLANS['profile_task_service_factory'] = PLANS['profile_owner_stop_task']
PLANS['profile_task_service_construction'] = (
    ('task_service_construct_91d390', 0x91D390, 77),
    ('task_service_factory_2a82270', 0x2A82270, 2623))
PLANS['profile_task_service_completion'] = (
    ('task_service_slot_38_299b230', 0x299B230, 458),
    ('task_submit_491b960', 0x491B960, 1240))
PLANS['profile_task_completion_helpers'] = (
    ('task_completion_2705a40_context', 0x2705A40, 64),
    ('task_state_4916b70_context', 0x4916B70, 64),
    ('task_service_base_construct_2997a90', 0x2997A90, 211),
    ('task_service_queue_get_921670', 0x921670, 39),
    ('task_service_policy_29a36f0', 0x29A36F0, 508))
PLANS['profile_persistence_work'] = (
    ('profile_dirty_work_92fbe0', 0x92FBE0, 3126),
    ('profile_work_prepare_957770_context', 0x957770, 32),
    ('profile_work_callback_9372f0_context', 0x9372F0, 32),
    ('profile_work_type_937670_context', 0x937670, 32))
PLANS['profile_persistence_owner'] = (
    ('profile_root_construct_90e9b0', 0x90E9B0, 83),
    ('profile_root_setup_91b520', 0x91B520, 461),
    ('profile_work_result_92b8c0', 0x92B8C0, 525),
    ('profile_work_gate_construct_948a00', 0x948A00, 157))
PLANS['profile_persistence_updates'] = (
    ('profile_update_92ca90', 0x92CA90, 295),
    ('profile_root_lookup_927a60', 0x927A60, 594),
    ('profile_update_92f230', 0x92F230, 313))
PLANS['profile_persistence_dispatch'] = (
    ('profile_dispatch_92cbc0', 0x92CBC0, 454),
    ('profile_catalog_read_927550', 0x927550, 1289))
PLANS['profile_persistence_receiver'] = (
    ('profile_request_a3f220', 0xA3F220, 154),
    ('profile_persistence_construct_a293b0', 0xA293B0, 998))
PLANS['profile_persistence_schedule'] = (
    ('profile_request_schedule_a3f6d0', 0xA3F6D0, 1122),)
PLANS['profile_persistence_stages'] = (
    ('profile_request_gate_a35e40', 0xA35E40, 535),
    ('profile_request_prepare_a3e590', 0xA3E590, 742),
    ('profile_request_collect_a30680', 0xA30680, 481),
    ('profile_request_write_a42c20', 0xA42C20, 996),
    ('profile_request_finish_a350c0', 0xA350C0, 566),
    ('profile_request_release_a376b0', 0xA376B0, 197),
    ('profile_request_stop_a34fa0', 0xA34FA0, 278))
PLANS['profile_storage_completion'] = (
    ('profile_storage_submit_2b1f9b0', 0x2B1F9B0, 408),
    ('profile_storage_payload_a3a3c0', 0xA3A3C0, 1348),
    ('profile_storage_sync_callback_a45920', 0xA45920, 180),
    ('profile_storage_async_callback_a45cd0', 0xA45CD0, 191),
    ('profile_storage_owner_9226b0_context', 0x9226B0, 32))
PLANS['profile_storage_provider'] = (
    ('profile_storage_operation_2b1f810', 0x2B1F810, 407),)
PLANS['profile_save_initiators'] = (
    ('profile_save_caller_512e6d0', 0x512E6D0, 861),
    ('profile_save_caller_5160c20', 0x5160C20, 930),
    ('profile_storage_dispatch_2b1f6a0', 0x2B1F6A0, 360))
PLANS['profile_storage_owner_chain'] = (
    ('profile_current_1e9a200', 0x1E9A200, 28),
    ('profile_manager_storage_a014e0_context', 0xA014E0, 32),
    ('profile_operation_construct_9f9240', 0x9F9240, 347))
PLANS['profile_storage_operation_type'] = (
    ('profile_operation_type_981b80', 0x981B80, 131),)
PLANS['profile_storage_operation_wait'] = (
    ('profile_operation_wait_994a40', 0x994A40, 165),
    ('profile_operation_state_9b5e00_context', 0x9B5E00, 32))
PLANS['profile_storage_association'] = (
    ('profile_storage_associate_9fcdb0', 0x9FCDB0, 1735),)
PLANS['profile_save_request_callers'] = (PLANS['profile_persistence_updates'][0],)
PLANS['profile_save_lifecycle'] = (
    ('profile_save_wrapper_919440', 0x919440, 33),
    ('profile_save_batch_91c540', 0x91C540, 888),
    ('profile_save_request_91ea60', 0x91EA60, 332),
    ('profile_save_request_929160', 0x929160, 84),
    ('profile_save_wrapper_9aba10', 0x9ABA10, 53),
    ('profile_save_request_a32a60', 0xA32A60, 166),
    ('profile_save_wrapper_1e9cad0', 0x1E9CAD0, 58))
PLANS['profile_storage_candidate_type'] = (
    ('storage_candidate_slot_48_2b646b0', 0x2B646B0, 2950),
    ('storage_candidate_slot_158_2b65ca0', 0x2B65CA0, 2774))
PLANS['profile_storage_candidate_construction'] = (
    ('storage_candidate_construct_2b4e4c0', 0x2B4E4C0, 2038),
    ('storage_candidate_destroy_2b4fe00', 0x2B4FE00, 1279))
PLANS['profile_storage_factory'] = (
    ('storage_candidate_factory_2b39ec0', 0x2B39EC0, 670),
    ('profile_operation_completed_9aa250_context', 0x9AA250, 32),
    ('profile_save_forward_91d550_context', 0x91D550, 16),
    ('profile_save_prepare_91d560', 0x91D560, 476))
PLANS['profile_storage_factory_callers'] = (PLANS['profile_storage_factory'][0],)
PLANS['profile_storage_selection'] = (
    ('storage_select_32b7a10', 0x32B7A10, 756),)
PLANS['profile_storage_user_type'] = (
    ('storage_user_get_32b7060', 0x32B7060, 62),
    ('storage_user_context_32ac3e0', 0x32AC3E0, 62),
    ('storage_user_gate_d6c340_context', 0xD6C340, 16))
PLANS['profile_storage_user_construction'] = (
    ('storage_user_construct_32b3140', 0x32B3140, 419),
    ('storage_user_destroy_32b3ca0', 0x32B3CA0, 499))
PLANS['profile_storage_user_ownership'] = (
    ('storage_user_derived_construct_32a9b20', 0x32A9B20, 733),
    ('storage_user_release_32aa030', 0x32AA030, 554),
    ('storage_unregister_2b3e8a0', 0x2B3E8A0, 262),
    ('storage_fallback_factory_2b39c10', 0x2B39C10, 237))
PLANS['profile_storage_derived_selection'] = (
    ('storage_user_select_32ac580', 0x32AC580, 460),)
PLANS['profile_load_dispatch_callers'] = (
    ('profile_manager_load_a03430', 0xA03430, 1105),)
PLANS['profile_load_slot_calls'] = PLANS['profile_load_dispatch_callers']
PLANS['profile_manager_creation'] = PLANS['profile_manager'][:2]
PLANS['profile_manager_acquisition'] = (
    ('manager_factory_9fe610', 0x9FE610, 126),
    ('manager_factory_9fe820', 0x9FE820, 230))
PLANS['profile_manager_registry'] = (
    ('facade_record_a01840', 0xA01840, 401),
    ('facade_manager_method_9fc790', 0x9FC790, 832),
    ('manager_registry_get_16a7ae0', 0x16A7AE0, 30),
    ('manager_registry_set_16a99e0_context', 0x16A99E0, 32),
    ('manager_registry_base_construct_1741d10', 0x1741D10, 96))
PLANS['profile_manager_registry_callbacks'] = (
    ('registry_create_9fdc20', 0x9FDC20, 48),
    ('registry_callback_9ff100', 0x9FF100, 48),
    ('registry_callback_a04590_context', 0xA04590, 32),
    ('registry_callback_a048d0_context', 0xA048D0, 32))
PLANS['profile_load_core'] = (
    ('profile_load_sync_9246c0', 0x9246C0, 1677),
    ('profile_load_async_91af80', 0x91AF80, 191),
    ('profile_reset_9ff020', 0x9FF020, 81))
PLANS['profile_load_extended_dispatch'] = PLANS['profile_load_dispatch_callers']
PLANS['profile_facade_selection_callers'] = (
    ('facade_select_mode_a08450', 0xA08450, 81),)
PLANS['profile_load_tail_dispatch'] = PLANS['profile_load_dispatch_callers']
PLANS['profile_load_forwarders'] = (
    ('virtual_forward_1672fd8_context', 0x1672FD8, 16),
    ('virtual_forward_2a3aee0_context', 0x2A3AEE0, 16))
PLANS['profile_device_load_controller'] = (
    ('profile_device_load_9632a0', 0x9632A0, 1690),)
PLANS['profile_device_load_callers'] = PLANS['profile_device_load_controller']
PLANS['profile_device_load_completion'] = (
    ('device_load_result_9679f0', 0x9679F0, 582),
    ('device_load_callback_976260', 0x976260, 226))
PLANS['profile_device_load_entry'] = (
    ('device_load_caller_4e88700', 0x4E88700, 971),
    ('device_load_complete_965300', 0x965300, 294))
PLANS['profile_state_pump_labels'] = PLANS['profile_device_load_controller']
PLANS['profile_device_load_entry_callers'] = (
    ('device_load_caller_4e88700', 0x4E88700, 971),)
PLANS['profile_state_pump'] = (
    ('profile_states_eca570', 0xECA570, 13651),
    ('profile_save_pump_ec52b0', 0xEC52B0, 180))
PLANS['profile_signin_load_callers'] = (
    ('signin_load_4e6dc00', 0x4E6DC00, 618),
    ('signin_load_4ea3920', 0x4EA3920, 1784))
PLANS['profile_native_pumps'] = (
    ('profile_state_pump_968500', 0x968500, 257),
    ('profile_save_pump_968610', 0x968610, 257))
PLANS['profile_signin_retirement'] = (
    ('profile_stream_pump_9682d0', 0x9682D0, 557),
    ('profile_signin_failure_9572e0', 0x9572E0, 429))
PLANS['profile_retirement_callers'] = (
    ('profile_retirement_9572e0', 0x9572E0, 429),)
PLANS['profile_user_player_lookup'] = (
    ('player_from_user_a016c0', 0xA016C0, 98),)
PLANS['profile_signin_load_result'] = (
    ('signin_load_result_4e99600', 0x4E99600, 3712),)
PLANS['profile_signin_entry_callers'] = (
    ('signin_player_4ea3920', 0x4EA3920, 1784),)
PLANS['profile_signin_initiators'] = (
    ('signin_initiator_4e7f050', 0x4E7F050, 1059),
    ('signin_continuation_4ea9070', 0x4EA9070, 142))
PLANS['profile_signin_finalize_callers'] = (
    ('signin_finalize_4e7f050', 0x4E7F050, 1059),)
PLANS['profile_signin_finalize_entry'] = (
    ('signin_finalize_entry_4e942b0', 0x4E942B0, 142),)
PLANS['profile_signin_request_state'] = (
    ('signin_update_4e94170', 0x4E94170, 317),
    ('signin_game_state_ec7970', 0xEC7970, 282))
PLANS['profile_signin_ui_owner'] = PLANS['profile_signin_finalize_entry']
PLANS['profile_signin_ui_construction'] = (
    ('signin_ui_construct_4e68bc0', 0x4E68BC0, 517),
    ('signin_ui_destroy_4e69e90', 0x4E69E90, 571))
PLANS['profile_signin_request_writers'] = PLANS['profile_signin_finalize_entry']
PLANS['profile_signin_queue_request'] = (
    ('signin_queue_request_4ea8b70', 0x4EA8B70, 110),)
PLANS['profile_signin_queue_binding'] = PLANS['profile_signin_queue_request']
PLANS['profile_signin_queue_install'] = (
    ('signin_queue_install_4e715e0', 0x4E715E0, 701),
    ('signin_queue_clone_4ea6520', 0x4EA6520, 69))
PLANS['profile_signin_queue_install_callers'] = (
    ('signin_queue_install_4e715e0', 0x4E715E0, 701),)
PLANS['profile_user_service_getter'] = (
    ('native_user_service_getter_32b7e50_context', 0x32B7E50, 32),)
PLANS['profile_signin_action'] = (
    ('signin_action_5239b00', 0x5239B00, 972),)
PLANS['profile_user_service_owner'] = PLANS['profile_user_service_getter']
PLANS['profile_user_service_registration'] = (
    ('native_user_service_setter_32ba1e0_context', 0x32BA1E0, 16),)
PLANS['profile_user_service_construction'] = (
    ('native_user_service_construct_32a26d0', 0x32A26D0, 1472),)
PLANS['profile_user_service_type'] = (
    ('native_user_service_type_32b3450', 0x32B3450, 1146),)
PLANS['profile_user_service_selection'] = (
    ('native_user_selection_32ba740', 0x32BA740, 552),)
PLANS['profile_user_selection_factory'] = (
    ('native_user_selection_factory_32b6300', 0x32B6300, 279),)
PLANS['profile_user_selection_operation'] = (
    ('native_user_operation_32b6050', 0x32B6050, 473),)
PLANS['profile_user_selection_begin'] = (
    ('native_user_selection_begin_32b5770', 0x32B5770, 94),)
PLANS['profile_user_selection_import'] = (
    ('native_user_selection_wrapper_5eac170_context', 0x5EAC170, 16),)
PLANS['profile_user_selection_wrapper'] = (
    ('native_user_selection_wrapper_5eac170', 0x5EAC170, 118),)
PLANS['profile_signin_action_cleanup'] = (
    ('profile_cleanup_all_9570b0', 0x9570B0, 558),
    ('profile_user_initialize_955f70', 0x955F70, 558),
    ('profile_manager_notify_96e0b0', 0x96E0B0, 355))
PLANS['profile_all_retirement_callers'] = (
    ('profile_retire_all_9570b0', 0x9570B0, 558),)
PLANS['profile_retirement_controller'] = (
    ('profile_retirement_controller_5252170', 0x5252170, 514),)
PLANS['profile_retirement_controller_callers'] = PLANS['profile_retirement_controller']
PLANS['profile_retirement_trigger'] = (
    ('profile_retirement_trigger_5244200', 0x5244200, 189),
    ('profile_retirement_tail_be1ca0', 0xBE1CA0, 1298))
PLANS['profile_retirement_trigger_callers'] = (
    ('profile_retirement_trigger_5244200', 0x5244200, 189),)
PLANS['profile_retirement_prepare'] = (
    ('profile_retirement_prepare_887d00', 0x887D00, 870),)
PLANS['profile_retirement_ui_state'] = (
    ('profile_retirement_ui_state_5250d80', 0x5250D80, 3225),
    ('profile_retirement_forward_5262360_context', 0x5262360, 32))
PLANS['profile_retirement_state_guards'] = (
    ('profile_retirement_service_ebc500_context', 0xEBC500, 16),
    ('profile_retirement_guard_a37d10_context', 0xA37D10, 16),
    ('profile_retirement_guard_a2e830_context', 0xA2E830, 16))
PLANS['profile_retirement_ui_owner'] = PLANS['profile_retirement_ui_state']
PLANS['profile_retirement_confirm_binding'] = PLANS['profile_retirement_trigger_callers']
PLANS['profile_retirement_ui_construction'] = (
    ('profile_retirement_ui_construct_52324a0', 0x52324A0, 1924),
    ('profile_retirement_ui_destroy_5234540', 0x5234540, 675),
    ('profile_retirement_confirm_5236200', 0x5236200, 819))
PLANS['profile_retirement_confirm_callers'] = (
    ('profile_retirement_confirm_5236200', 0x5236200, 819),)
PLANS['profile_retirement_user_operations'] = (
    ('retirement_user_slot40_32ba200', 0x32BA200, 142),
    ('retirement_user_slot50_32b9d20', 0x32B9D20, 108),
    ('retirement_user_slote8_32b6230', 0x32B6230, 112),
    ('retirement_user_slotf0_32b6c90', 0x32B6C90, 73))
PLANS['profile_retirement_user_factory'] = (
    ('retirement_user_factory_32aaf60', 0x32AAF60, 203),)
PLANS['profile_retirement_ui_delegate'] = PLANS['profile_retirement_confirm_callers']
PLANS['profile_retirement_dialog_binding'] = (
    ('retirement_dialog_binding_525cdd0', 0x525CDD0, 2485),)
PLANS['profile_player_stop_callers'] = (
    ('player_stop_9fdda0', 0x9FDDA0, 169),)
PLANS['profile_player_stop_slot_calls'] = PLANS['profile_player_stop_callers']
PLANS['profile_player_stop_getter_calls'] = PLANS['profile_player_stop_callers']
PLANS['profile_player_stop_candidates'] = (
    ('stop_candidate_4ad440', 0x4AD440, 524),
    ('stop_candidate_8f1790', 0x8F1790, 5147),
    ('stop_candidate_99dd40', 0x99DD40, 286))
PLANS['server_account_header_labels'] = PLANS['economy']
PLANS['server_account_pause_bindings'] = PLANS['economy']
PLANS['server_account_player_bar_properties'] = (
    ('bar_credits_registration_39b4d40', 0x39B4D40, 261),
    ('bar_user_registration_39b63b0', 0x39B63B0, 261),
    ('bar_introduced_registration_39b51c0', 0x39B51C0, 261),
    ('bar_credits_get_39a3eb0', 0x39A3EB0, 151),
    ('bar_user_get_39a4bc0', 0x39A4BC0, 175),
    ('bar_credits_set_39b0200', 0x39B0200, 171),
    ('bar_user_set_39b0d30', 0x39B0D30, 70))
PLANS['server_account_player_bar_type'] = (
    ('player_bar_type_forwarder_39a34c0', 0x39A34C0, 5),
    ('player_bar_type_399b8c0', 0x399B8C0, 517))
PLANS['server_account_header_updates'] = (
    ('bar_user_assign_39b70e0', 0x39B70E0, 176),
    ('formatted_name_assign_43220b0', 0x43220B0, 185),
    ('ui_notify_forwarder_3b9d7b0_context', 0x3B9D7B0, 16),
    ('ui_notify_dispatch_3c65ef0', 0x3C65EF0, 376),
    ('bar_delete_39a0490', 0x39A0490, 78),
    ('bar_virtual30_39a5690', 0x39A5690, 30))
PLANS['server_account_header_user_writers'] = (
    ('bar_user_assign_39b70e0', 0x39B70E0, 176),)
PLANS['server_account_header_bar_type_refs'] = PLANS['server_account_player_bar_type']
PLANS['server_account_header_lifetime'] = (
    ('bar_construct_399f0e0', 0x399F0E0, 534),
    ('bar_destroy_399fa60', 0x399FA60, 405))
PLANS['server_account_header_initial_callback'] = (
    ('bar_initial_forwarder_39b34f0_context', 0x39B34F0, 16),
    ('bar_initial_callback_copy_39b30d0', 0x39B30D0, 51),
    ('bar_initial_submit_38d2730', 0x38D2730, 116),
    ('bar_interface30_39a75f0', 0x39A75F0, 147),
    ('bar_interface38_39a69a0', 0x39A69A0, 64))
PLANS['server_account_header_dispatch'] = (
    ('bar_initialize_39a4ee0', 0x39A4EE0, 1208),
    ('bar_event_update_39b1790', 0x39B1790, 2793),
    ('bar_dispatch_301cbf0', 0x301CBF0, 523))
PLANS['server_account_header_dispatch_completion'] = (
    ('ui_context_available_3d3cfe0', 0x3D3CFE0, 32),
    ('ui_context_current_3c60150', 0x3C60150, 36),
    ('ui_context_target_3d354d0', 0x3D354D0, 28),
    ('ui_work_enqueue_3ad4980', 0x3AD4980, 238),
    ('ui_work_invoke_3013340', 0x3013340, 220),
    ('ui_callable_destroy_194cbd0', 0x194CBD0, 67))
PLANS['server_account_header_observer_callbacks'] = (
    ('bar_observer_39b3500', 0x39B3500, 71),
    ('bar_observer_39b3490', 0x39B3490, 71))
PLANS['server_account_header_native_refresh'] = (
    ('bar_native_refresh_39b2760', 0x39B2760, 1606),
    ('bar_native_refresh_39b23c0', 0x39B23C0, 915))
PLANS['server_account_ui_value_factories'] = (
    ('ui_box_uint_453af0', 0x453AF0, 403),
    ('ui_string_wrap_2f95c80', 0x2F95C80, 259))
PLANS['server_account_ui_string_lifetime'] = (
    ('ui_string_proxy_destroy_2f959d0', 0x2F959D0, 179),)
PLANS['server_account_ui_property_dispatch'] = (
    ('ui_simple_property_value_443dc0',0x443DC0,30),
    ('ui_simple_property_slot18_4424c0_context',0x4424C0,16))
PLANS['server_account_bar_subscription_owner'] = (
    ('bar_subscriptions_construct_38e9df0',0x38E9DF0,46),
    ('bar_subscribe_2fc7880',0x2FC7880,139),
    ('bar_subscribe_2fc77f0',0x2FC77F0,139))
PLANS['server_account_bar_subscription_storage'] = (
    ('bar_bus_lookup_141e4a0',0x141E4A0,49),
    ('bar_subscriptions_bind_2fbabb0',0x2FBABB0,205),
    ('bar_bus_subscribe_2fc7a80',0x2FC7A80,357),
    ('bar_bus_subscribe_2fc7910',0x2FC7910,357))
PLANS['server_account_bar_subscription_registry'] = (
    ('bar_subscriptions_initialize_2fbac80',0x2FBAC80,385),
    ('bar_subscriptions_store_2fc7bf0',0x2FC7BF0,819))
PLANS['server_account_bar_listener_insert'] = (
    ('bar_listener_insert_4076900',0x4076900,145),)
PLANS['server_account_bar_listener_storage'] = (
    ('bar_listener_store_40769a0',0x40769A0,418),
    ('bar_listener_key_407cde0',0x407CDE0,313))
PLANS['server_account_bar_listener_vector'] = (
    ('bar_listener_vector_insert_4075360',0x4075360,1257),)
PLANS['server_account_bar_event_key'] = (
    ('bar_event_key_literal_4019060',0x4019060,134),)
PLANS['server_account_level_properties'] = (
    ('user_formatted_property_431d1d0',0x431D1D0,261),)
PLANS['server_account_level_registration'] = (
    ('user_profile_properties_43103b0',0x43103B0,766),)
PLANS['server_account_level_property_types'] = (
    ('user_property_4320c60',0x4320C60,261),
    ('user_property_386fec0',0x386FEC0,261),
    ('user_property_39b4580',0x39B4580,261),
    ('user_property_431e640',0x431E640,261),
    ('user_property_39b65d0',0x39B65D0,261))
PLANS['server_account_level_value'] = (
    ('user_xp_get_385cee0',0x385CEE0,215),
    ('user_xp_set_3865090',0x3865090,79),
    ('user_xp_type_3b222f0',0x3B222F0,526))
PLANS['server_account_level_converter'] = PLANS['server_account_level_value']
PLANS['server_account_level_conversion'] = (
    ('xp_converter_convert_39be060',0x39BE060,997),
    ('xp_converter_interface_39c27f0_context',0x39C27F0,16),
    ('xp_converter_type_39bef90_context',0x39BEF90,16),
    ('xp_converter_virtual30_39c0250',0x39C0250,30))
PLANS['server_account_level_calculation'] = (
    ('xp_converter_text_39bf680',0x39BF680,425),
    ('xp_converter_style_39bf2b0',0x39BF2B0,416),
    ('xp_converter_unbox_39ba440',0x39BA440,504))
PLANS['server_account_level_thresholds'] = (
    ('xp_prestige_lookup_a17470_context',0xA17470,32),
    ('xp_level_lookup_a17560_context',0xA17560,32))
PLANS['server_account_level_box_lifetime'] = (
    ('xp_box_destroy_43f310',0x43F310,78),
    ('xp_box_type_468db0',0x468DB0,88))
PLANS['server_account_level_threshold_tables'] = (
    ('xp_prestige_lookup_a17470_extended_context',0xA17470,240),
    ('xp_level_lookup_a17560_extended_context',0xA17560,256))
PLANS['server_account_header_properties'] = (
    ('credits_property_registration_4dae570', 0x4DAE570, 252),
    ('credits_property_callback_4d70530', 0x4D70530, 151),
    ('gamertag_property_registration_4fa85e0', 0x4FA85E0, 252),
    ('gamertag_property_callback_4f805e0', 0x4F805E0, 325),
    ('formatted_gamertag_callback_4306830', 0x4306830, 178),
    ('formatted_gamertag_callback_4314520', 0x4314520, 70))
PLANS['server_account_header_types'] = (
    ('credits_type_forwarder_4d688b0', 0x4D688B0, 5),
    ('gamertag_type_forwarder_4f7de20', 0x4F7DE20, 5),
    ('formatted_type_forwarder_4303e80', 0x4303E80, 5),
    ('credits_type_4d4b770', 0x4D4B770, 499),
    ('gamertag_type_4f6c390', 0x4F6C390, 233),
    ('formatted_type_42f9df0', 0x42F9DF0, 515))
PLANS['profile_alternate_initialize'] = (
    ('profile_apply_display_settings_91a6e0', 0x91A6E0, 978),
    ('facade_entry_a0a880', 0xA0A880, 70))
PLANS['profile_signin_alternate_gate'] = PLANS['profile_signin_action']
PLANS['profile_default_initialization'] = (
    ('profile_audio_defaults_926fa0', 0x926FA0, 1446),
    ('profile_initialize_event_9256c0', 0x9256C0, 733))
PLANS['profile_stream_load_start'] = (
    ('profile_stream_start_96e220', 0x96E220, 249),)
PLANS['profile_stream_load_states'] = (
    ('profile_stream_initial_937df0', 0x937DF0, 1753),
    ('profile_stream_state_9384e0', 0x9384E0, 311),
    ('profile_stream_state_938730', 0x938730, 173),
    ('profile_stream_state_9387e0', 0x9387E0, 308))
PLANS['profile_stream_remaining_states'] = (
    ('profile_stream_state_938980', 0x938980, 312),
    ('profile_stream_state_938ac0', 0x938AC0, 310),
    ('profile_stream_state_938c00', 0x938C00, 305),
    ('profile_stream_state_938d40', 0x938D40, 666),
    ('profile_stream_state_938fe0', 0x938FE0, 347),
    ('profile_stream_state_939140', 0x939140, 335),
    ('profile_stream_state_9392f0', 0x9392F0, 295),
    ('profile_stream_state_939420', 0x939420, 1721))
PLANS['profile_stream_reader_labels'] = PLANS['profile_stream_load_start']
PLANS['profile_stream_readers'] = (
    ('profile_game_save_stream_927cc0', 0x927CC0, 410),
    ('profile_options_stream_929000', 0x929000, 286))
PLANS['profile_stream_reader_callers'] = PLANS['profile_stream_readers']
PLANS['profile_storage_load_controller'] = (
    ('profile_storage_load_a38210', 0xA38210, 3295),)
PLANS['profile_storage_load_callers'] = PLANS['profile_storage_load_controller']
PLANS['profile_storage_load_task'] = (
    ('profile_storage_load_task_a3a270', 0xA3A270, 322),)
PLANS['profile_storage_load_task_callers'] = PLANS['profile_storage_load_task']
PLANS['profile_storage_load_callback'] = (
    ('profile_storage_load_callback_a459f0', 0xA459F0, 250),)
PLANS['profile_storage_load_binding'] = PLANS['profile_storage_load_callback']
PLANS['profile_storage_load_request'] = (
    ('profile_storage_load_request_a37f80', 0xA37F80, 646),)
PLANS['profile_storage_load_request_callers'] = PLANS['profile_storage_load_request']
PLANS['profile_storage_load_selection'] = (
    ('profile_load_container_a36db0', 0xA36DB0, 1040),
    ('profile_load_submit_2b233f0', 0x2B233F0, 494),
    ('profile_load_no_container_a39ee0', 0xA39EE0, 181))
PLANS['profile_storage_load_provider'] = (
    ('profile_load_provider_dispatch_2b23040', 0x2B23040, 513),)
PLANS['profile_storage_read_operation'] = (
    ('profile_read_operation_2b20210', 0x2B20210, 320),)
ECONOMY_TARGETS = {0x5F3380: 'credit_getter', 0xE23050: 'credit_setter'}
LIFECYCLE_TARGETS = {rva: name for name, rva, _ in PLANS['lifecycle']}


class CaptureError(ValueError):
    pass


def bounded(path, maximum):
    with Path(path).open('rb') as stream:
        data = stream.read(maximum+1)
    if len(data) > maximum:
        raise CaptureError('metadata exceeds bounds')
    return data


def start_ticks(process):
    try:
        return int(bounded(process/'stat', 8192).rsplit(b')', 1)[1].split()[19])
    except (ValueError, IndexError):
        raise CaptureError('process identity unavailable') from None


def is_game(process):
    raw = bounded(process/'cmdline', 8192).split(b'\0', 1)[0]
    return raw.replace(b'\\', b'/').rsplit(b'/', 1)[-1].lower() == b'forzahorizon6.exe'


def inventory(proc=Path('/proc')):
    result = []
    for process in proc.iterdir():
        if not process.name.isdecimal():
            continue
        try:
            if is_game(process):
                result.append(int(process.name))
        except (OSError, CaptureError):
            continue
        if len(result) > 16:
            raise CaptureError('too many candidate processes')
    return sorted(result)


def mappings(process):
    result = []
    for line in bounded(process/'maps', 1024*1024).splitlines():
        fields = line.split(None, 5)
        if len(fields) < 5:
            raise CaptureError('invalid mappings')
        try:
            begin, end = (int(item, 16) for item in fields[0].split(b'-'))
            major, minor = (int(item, 16) for item in fields[3].split(b':'))
            inode = int(fields[4])
            offset = int(fields[2], 16)
        except ValueError:
            raise CaptureError('invalid mappings') from None
        if not 0 <= begin < end or len(fields[1]) != 4:
            raise CaptureError('invalid mappings')
        result.append((begin, end, fields[1], major, minor, inode, offset))
    return result


def mapped(entries, address, size, identity, *, executable=False, process=None, game=None):
    matches = [item for item in entries if item[0] <= address and address+size <= item[1]]
    if len(matches) != 1:
        raise CaptureError('code mapping unavailable')
    begin, _, permissions, major, minor, inode, _ = matches[0]
    backed = (major, minor, inode) == (os.major(identity.st_dev), os.minor(identity.st_dev), identity.st_ino)
    # The computer runtime exposes a mount-namespace device alias. Require the
    # same inode AND a kernel map_files link to the exact selected executable.
    if not backed and inode == identity.st_ino and process is not None and game is not None:
        try:
            link = process/'map_files'/f'{begin:x}-{matches[0][1]:x}'
            backed = Path(os.readlink(link)).resolve() == game.resolve()
        except OSError:
            pass
    # Wine's protected .text is anonymous after unpacking. This is permitted only
    # for executable-section reads after header backing and startup anchors pass.
    if (permissions[0:1] != b'r' or executable and permissions[2:3] != b'x' or
            not backed and not (executable and inode == 0)):
        raise CaptureError('code mapping identity unavailable')
    return begin


def exact_read(fd, address, size):
    data = os.pread(fd, size, address)
    if len(data) != size:
        raise CaptureError('short code read')
    return data


def mapped_code_span(entries, address, size, identity):
    """Validate every mapping in a contiguous executable window, without gaps."""
    end = address+size
    regions = sorted(item for item in entries if item[0] < end and address < item[1])
    cursor = address
    for index, region in enumerate(regions):
        begin, limit = region[:2]
        if not begin <= cursor < limit or index and begin != cursor:
            raise CaptureError('code mapping gap or overlap')
        count = min(limit, end)-cursor
        mapped(entries, cursor, count, identity, executable=True)
        cursor += count
    if cursor != end:
        raise CaptureError('code mapping unavailable')


def pe_identity(read):
    dos = read(0, 64)
    offset = struct.unpack_from('<I', dos, 60)[0]
    if dos[:2] != b'MZ' or not 64 <= offset <= 4096:
        raise CaptureError('unsupported executable headers')
    header = read(offset, 24)
    signature, machine, sections, timestamp = struct.unpack_from('<4sHHI', header)
    optional_size = struct.unpack_from('<H', header, 20)[0]
    if (signature != b'PE\0\0' or machine != 0x8664 or timestamp != TIMESTAMP or
            not 1 <= sections <= 96 or not 112 <= optional_size <= 4096):
        raise CaptureError('unsupported executable headers')
    optional = read(offset+24, optional_size)
    if (struct.unpack_from('<H', optional)[0] != 0x20B or
            struct.unpack_from('<Q', optional, 24)[0] != BASE or
            struct.unpack_from('<I', optional, 56)[0] != IMAGE_SIZE):
        raise CaptureError('unsupported executable headers')
    table = read(offset+24+optional_size, sections*40)
    executable = []
    for index in range(sections):
        size, rva = struct.unpack_from('<II', table, index*40+8)
        flags = struct.unpack_from('<I', table, index*40+36)[0]
        if flags & 0x20000000:
            executable.append((rva, rva+size))
    if not all(any(begin <= rva and rva+size <= end for begin, end in executable)
               for _, rva, size in WINDOWS):
        raise CaptureError('capture windows are not executable code')
    return dos, header, optional, table


def candidates(data, rva, targets=None, iats=None):
    """Byte-pattern candidates only; disassembly must establish instruction boundaries."""
    for found in re.finditer(rb'(?=([\xe8\xe9].{4}|\xff[\x15\x25].{4}|[\x48\x4c]\x8d[\x05\x0d\x15\x1d\x25\x2d\x35\x3d].{4}))', data, re.DOTALL):
        instruction = found[1]
        relative = struct.unpack_from('<i', instruction, len(instruction)-4)[0]
        target = rva+found.start()+len(instruction)+relative
        names = (IATS if iats is None else iats) if len(instruction) == 6 else (THUNKS if targets is None else targets)
        if target in names:
            yield dict(rva=rva+found.start(), target_rva=target, target=names[target],
                       kind={5: 'relative', 6: 'indirect_iat', 7: 'code_reference'}[len(instruction)],
                       instruction_hex=instruction.hex())


def garage_scene_type_candidates(data, rva):
    """Fixed public scene-name references, including SSO SIMD literal loads.

    These remain byte candidates. A named full-function capture/disassembly is
    required before inferring any type or callable constructor contract.
    """
    targets,_=scan_targets('server_garage_scene_types')
    yield from candidates(data,rva,targets,{})
    seen=set()
    pattern=rb'(?=((?:[\xf2\xf3\x66])?(?:[\x40-\x4f])?\x0f[\x10\x28\x6f][\x05\x0d\x15\x1d\x25\x2d\x35\x3d].{4}))'
    for found in re.finditer(pattern,data,re.DOTALL):
        instruction=found[1];end=rva+found.start()+len(instruction)
        target=end+struct.unpack_from('<i',instruction,len(instruction)-4)[0]
        if target not in targets or (end,target) in seen:continue
        seen.add((end,target))
        yield dict(rva=rva+found.start(),target_rva=target,target=targets[target],
                   kind='data_reference',instruction_hex=instruction.hex())


def garage_collection_access_candidates(data,rva):
    """Fixed CarSelect method region and two proven UI collection offsets only."""
    pattern=rb'[\x48\x4c][\x89\x8d][\x80-\xbf](?:\xd0\x04\x00\x00|\x28\x05\x00\x00)'
    for found in re.finditer(pattern,data):
        at=rva+found.start()
        if not 0x4D50000<=at<0x4DD5000:continue
        field=struct.unpack_from('<I',found.group(),3)[0]
        yield dict(rva=at,kind='field_access_candidate',
                   target='car_select_collection' if field==0x4D0 else 'car_select_groups',
                   instruction_hex=found.group().hex())


def removal_subscription_candidates(data, rva):
    """Fixed category-3/event-2 argument byte patterns, not instruction proof."""
    pattern = rb'(?:\x41\xb8\x02\x00\x00\x00.{0,48}?\xb2\x03|\xb2\x03.{0,48}?\x41\xb8\x02\x00\x00\x00)'
    for found in re.finditer(pattern, data, re.DOTALL):
        yield dict(rva=rva+found.start(), kind='argument_pattern',
                   target='removal_subscription_candidate', category=3, event_number=2,
                   instruction_hex=found.group().hex())


def task_service_store_candidates(data, rva):
    """Fixed RIP-relative stores to the observed task-service global only."""
    pattern = rb'(?=([\x48\x4c]\x89[\x05\x0d\x15\x1d\x25\x2d\x35\x3d].{4}))'
    for found in re.finditer(pattern, data, re.DOTALL):
        raw = found[1]
        target = rva+found.start()+7+struct.unpack_from('<i', raw, 3)[0]
        if target == 0xAAF29F8:
            yield dict(rva=rva+found.start(), kind='global_store_candidate',
                       target='task_service_global', target_rva=target,
                       instruction_hex=raw.hex())


def user_service_store_candidates(data, rva):
    """Fixed native-user singleton stores; receiver construction needs proof."""
    for found in re.finditer(rb'(?=([\x48\x4c]\x89[\x05\x0d\x15\x1d\x25\x2d\x35\x3d].{4}))', data, re.DOTALL):
        raw = found[1]
        target = rva+found.start()+7+struct.unpack_from('<i', raw, 3)[0]
        if target == 0xA8EAEA8:
            yield dict(rva=rva+found.start(), kind='global_store_candidate',
                       target='native_user_service_global', target_rva=target,
                       instruction_hex=raw.hex())


def profile_load_dispatch_candidates(data, rva):
    """Fixed facade-getter then slot-110 patterns; receiver identity unproved."""
    slot = rb'(?:\xff[\x90-\x97]|[\x48\x4c]\x8b[\x80-\xbf])\x10\x01\x00\x00'
    for found in re.finditer(rb'(?=\xe8....)', data, re.DOTALL):
        at = found.start()
        target = rva+at+5+struct.unpack_from('<i', data, at+1)[0]
        if target != 0xA03F80:
            continue
        for access in re.finditer(slot, data[at+5:at+133], re.DOTALL):
            yield dict(rva=rva+at+5+access.start(), kind='virtual_slot_candidate',
                       target='profile_load_slot_110_candidate', getter_rva=rva+at,
                       instruction_hex=access.group().hex())


def profile_load_slot_candidates(data, rva, *, extended_only=False):
    """Slot-110 call/load with nearby R9 setup; receiver unproved."""
    pattern = (rb'[\x49\x4d]\x8b[\x80-\xbf]\x10\x01\x00\x00' if extended_only else
               rb'(?:\xff[\x90-\x97]|[\x48\x4c]\x8b[\x80-\xbf])\x10\x01\x00\x00')
    for found in re.finditer(pattern, data):
        call = None
        if found.group()[0] != 0xff:
            call = re.search(rb'(?:\x41)?\xff[\xd0-\xd7]', data[found.end():found.end()+32])
            if call is None:
                continue
        end = found.end() if call is None else found.end()+call.end()
        begin = max(0, found.start()-64)
        setup = list(re.finditer(rb'(?:[\x4c\x4d][\x8b\x8d][\x08-\x0f\x48-\x4f\x88-\x8f\xc8-\xcf]|'
                                 rb'[\x49\x4d]\x89[\xc1\xc9\xd1\xd9\xe1\xe9\xf1\xf9]|'
                                 rb'\x45[\x31\x33]\xc9|[\x41\x49]\xb9)',
                                 data[begin:end], re.DOTALL))
        if not setup:
            continue
        yield dict(rva=rva+found.start(), kind='virtual_call_candidate',
                   target='profile_load_slot_110_candidate',
                   argument_setup_rva=rva+begin+setup[-1].start(),
                   call_rva=rva+found.start() if call is None else rva+found.end()+call.start(),
                   evidence_end_rva=rva+end,
                   instruction_hex=found.group().hex())


def facade_selection_candidates(data, rva):
    """Fixed facade getter followed by slot-60 access; flow still needs proof."""
    for found in re.finditer(rb'(?=\xe8....)', data, re.DOTALL):
        at = found.start()
        if rva+at+5+struct.unpack_from('<i', data, at+1)[0] != 0xA03F80:
            continue
        pattern = rb'(?:\xff[\x50-\x57]|[\x48\x49\x4c\x4d]\x8b[\x40-\x7f])\x60'
        for access in re.finditer(pattern, data[at+5:at+85]):
            yield dict(rva=rva+at+5+access.start(), getter_rva=rva+at,
                       kind='virtual_slot_candidate', target='facade_selection_slot_60_candidate',
                       instruction_hex=access.group().hex())


def player_stop_getter_candidates(data, rva):
    """Known profile-facade getter followed by slot170; receiver needs proof."""
    for found in re.finditer(rb'(?=\xe8....)', data, re.DOTALL):
        at = found.start()
        if rva+at+5+struct.unpack_from('<i', data, at+1)[0] != 0xA03F80:
            continue
        for access in re.finditer(rb'\xff[\x90-\x97\xa0-\xa7]\x70\x01\x00\x00', data[at+5:at+165]):
            yield dict(rva=rva+at+5+access.start(), getter_rva=rva+at,
                       kind='virtual_slot_candidate', target='player_stop_slot_170_candidate',
                       instruction_hex=access.group().hex())


def profile_load_tail_candidates(data, rva):
    """Fixed slot-110 tail dispatch; forwarded arguments need no local setup."""
    for found in re.finditer(rb'\xff[\xa0-\xa7]\x10\x01\x00\x00', data):
        yield dict(rva=rva+found.start(), kind='virtual_tail_candidate',
                   target='profile_load_slot_110_tail_candidate',
                   instruction_hex=found.group().hex())


def scan_targets(plan):
    if plan == 'server_native_purchase_browser_price_properties':
        return {0x6E25418:'car_credit_cost_property_label',
                0x6E25438:'original_credit_cost_property_label'}, {}
    if plan == 'server_native_purchase_original_price_registrations':
        return {0x4D70270:'color_original_credit_price_getter',
                0x4D70310:'color_original_token_price_getter'}, {}
    if plan == 'server_native_purchase_input_registration':
        return {0x703C3F0:'color_initialize_select_functor_one',
                0x703C460:'color_initialize_select_functor_three'}, {}
    if plan == 'server_native_purchase_price_registrations':
        return {0x4D6D7F0:'color_credit_price_getter',
                0x4D6DB50:'color_alternate_price_getter'}, {}
    if plan == 'server_native_purchase_color_property_callers':
        return {0x4D688B0:'car_color_select_type_thunk'}, {}
    if plan == 'server_garage_group_item_callers':
        return {0x414B700:'indexed_enum_item_constructor'}, {}
    if plan == 'server_garage_group_item_construction':
        return {0x6E28688:'indexed_enum_item_primary_vtable'}, {}
    if plan == 'server_garage_record_labels':
        return {0x64802F8:'model_id_shared_label',0x6E24090:'model_id_record_label',
                0x6E25530:'fake_car_record_property_label'}, {}
    if plan == 'server_garage_record_contracts':
        return {0x6E26188:'car_record_type_label',0x703DA28:'source_collection_callback_vtable',
                0xAA47D30:'car_record_type_descriptor'}, {}
    if plan == 'server_garage_scene_types':
        return {0x6536A50:'car_select_garage_type_label',
                0x6536A78:'car_select_garage_pause_type_label',
                0x6536960:'car_select_buy_type_label'}, {}
    if plan == 'server_garage_bindings':
        # Exact static labels in the supported executable. Code xrefs only;
        # none of these names establishes a callable purchase/delivery ABI.
        return {0x703F888:'is_buy_car_scene_label',0x6E317C0:'car_items_label',
                0x7031F10:'purchase_car_label',0x64B9ED8:'garage_remove_car_label'}, {}
    if plan == 'server_account_level_converter':
        return {0x6D42E78:'xp_converter_type_label',0x6D42D70:'xp_converter_mode_label'}, {}
    if plan == 'server_account_header_bar_type_refs':
        return {0x6D3B310: 'player_bar_data_source_vtable'}, {}
    if plan == 'server_account_pause_bindings':
        return {0x6518720: 'credits_property_label',
                0x6CFA1F8: 'user_profile_property_label',
                0x6D3B478: 'credits_introduced_property_label'}, {}
    if plan == 'server_account_header_labels':
        return {0x64C7270: 'player_credits_label',
                0x68C79D8: 'gamer_tag_label',
                0x6E551B8: 'formatted_gamertag_label',
                0x70BC408: 'watermark_gamertag_label'}, {}
    if plan == 'profile_retirement_ui_delegate':
        return {0x7146FE8: 'profile_retirement_ui_delegate_vtable'}, {}
    if plan == 'profile_retirement_ui_owner':
        return {0x713E160: 'profile_retirement_ui_vtable'}, {}
    if plan == 'profile_retirement_confirm_binding':
        return {0x7146FB0: 'profile_retirement_callback_vtable'}, {}
    if plan == 'profile_storage_load_binding':
        return {0x64CACF0: 'profile_storage_load_callback_vtable'}, {}
    if plan == 'profile_stream_reader_labels':
        return {0x64AD4E0: 'load_profile_options_stream_label',
                0x64AD540: 'load_game_save_state_stream_label'}, {}
    if plan == 'profile_user_service_owner':
        return {0xA8EAEA8: 'native_user_service_global'}, {}
    if plan == 'profile_signin_queue_binding':
        return {0x707D110: 'signin_queue_callback_vtable'}, {}
    if plan == 'profile_signin_ui_owner':
        return {0x707A798: 'signin_ui_vtable'}, {}
    if plan == 'profile_state_pump_labels':
        return {0x6573DF0: 'pump_profile_states_label',
                0x6574550: 'pump_save_manager_label'}, {}
    if plan == 'profile_device_load_controller':
        return {0x64B04A0: 'load_profile_for_player_from_device_label'}, {}
    if plan == 'profile_storage_user_type':
        return {0x6C68620: 'storage_user_candidate_vtable'}, {}
    if plan == 'profile_storage_candidate_type':
        return {0x6BB5C90: 'storage_candidate_vtable'}, {}
    if plan == 'profile_facade_owner':
        return {0x64C5320: 'profile_facade_vtable'}, {}
    if plan == 'profile_remove_notification':
        return {0x64B03A8: 'remove_notification_vtable'}, {}
    if plan in ('startup', 'lifecycle'):
        return THUNKS, IATS
    if plan in ('economy', 'economy_callers', 'economy_chained_parents'):
        return ECONOMY_TARGETS, {}
    if plan == 'lifecycle_callers':
        return LIFECYCLE_TARGETS, {}
    if plan == 'profile_owner':
        return {0x64A8D18: 'profile_vtable', 0x917430: 'profile_destructor',
                0x92A240: 'profile_event_method', 0x90E370: 'profile_constructor',
                0xA03430: 'profile_manager_load', 0x64C4B08: 'profile_manager_vtable'}, {}
    return {rva: name for name, rva, _ in PLANS[plan]}, {}


def capture(pid, game, *, proc=Path('/proc'), scan=False, plan=None):
    plan = ('lifecycle' if scan else 'startup') if plan is None else plan
    if plan not in PLANS:
        raise CaptureError('unsupported named capture plan')
    wanted = WINDOWS if plan == 'startup' else PLANS[plan]
    if sum(size for _, _, size in wanted) > 65536:
        raise CaptureError('named capture exceeds export bound')
    if type(pid) is not int or pid <= 0:
        raise CaptureError('select an explicit positive process ID')
    game = Path(game)
    if game.is_symlink() or game.name.casefold() != 'forzahorizon6.exe':
        raise CaptureError('select the supported ordinary game executable')
    process = proc/str(pid)
    started = start_ticks(process)
    if not is_game(process):
        raise CaptureError('selected process is not the game')
    with game.open('rb') as executable:
        identity = os.fstat(executable.fileno())
        if not stat.S_ISREG(identity.st_mode) or not 0 < identity.st_size <= 1024**3:
            raise CaptureError('unsupported executable file')
        digest = hashlib.file_digest(executable, 'sha256').hexdigest() if hasattr(hashlib, 'file_digest') else None
        if digest is None:
            executable.seek(0)
            hashed = hashlib.sha256()
            for chunk in iter(lambda: executable.read(1024*1024), b''):
                hashed.update(chunk)
            digest = hashed.hexdigest()
        if digest != BUILD:
            raise CaptureError('unsupported executable digest')
        disk_headers = pe_identity(lambda offset, size: exact_read(executable.fileno(), offset, size))
        sections = []
        table = disk_headers[3]
        for at in range(0, len(table), 40):
            size, rva = struct.unpack_from('<II', table, at+8)
            if struct.unpack_from('<I', table, at+36)[0] & 0x20000000:
                sections.append((rva, rva+size))
        if sum(end-begin for begin, end in sections) > MAX_SCAN:
            raise CaptureError('executable scan exceeds bound')
        entries = mappings(process)
        mapped(entries, BASE, 64, identity, process=process, game=game)
        for _, rva, size in WINDOWS:
            mapped_code_span(entries, BASE+rva, size, identity)
        # No memory handle is opened before process/file/mapping validation.
        if start_ticks(process) != started or not is_game(process):
            raise CaptureError('process changed before capture')
        memory = os.open(process/'mem', os.O_RDONLY)
        try:
            def read_header(offset, size):
                mapped(entries, BASE+offset, size, identity, process=process, game=game)
                return exact_read(memory, BASE+offset, size)
            if pe_identity(read_header) != disk_headers:
                raise CaptureError('loaded executable identity differs')
            def read_code(rva, size, current=None):
                if not any(begin <= rva and rva+size <= end for begin, end in sections):
                    raise CaptureError('read is not declared executable code')
                if start_ticks(process) != started:
                    raise CaptureError('process changed during capture')
                mapped_code_span(mappings(process) if current is None else current, BASE+rva, size, identity)
                return exact_read(memory, BASE+rva, size)
            for rva, expected in ANCHORS:
                if read_code(rva, len(expected)) != expected:
                    raise CaptureError('supported runtime code anchor differs')
            windows = []
            scanned = 0
            matches = []
            if scan:
                deadline = time.monotonic()+30
                for begin, end in sections:
                    cursor, tail = begin, b''
                    while cursor < end:
                        if time.monotonic() >= deadline:
                            raise CaptureError('executable scan deadline reached')
                        current = mappings(process)
                        region = [m for m in current if m[0] <= BASE+cursor < m[1]]
                        if len(region) != 1:
                            raise CaptureError('executable mapping changed')
                        size = min(1024*1024, end-cursor, region[0][1]-BASE-cursor)
                        chunk = read_code(cursor, size, current)
                        targets, iats = scan_targets(plan)
                        if plan == 'profile_removal_subscriptions':
                            selected = removal_subscription_candidates(tail+chunk, cursor-len(tail))
                        elif plan == 'profile_task_service_factory':
                            selected = task_service_store_candidates(tail+chunk, cursor-len(tail))
                        elif plan == 'profile_load_dispatch_callers':
                            selected = profile_load_dispatch_candidates(tail+chunk, cursor-len(tail))
                        elif plan == 'profile_load_slot_calls':
                            selected = profile_load_slot_candidates(tail+chunk, cursor-len(tail))
                        elif plan == 'profile_load_extended_dispatch':
                            selected = profile_load_slot_candidates(tail+chunk, cursor-len(tail), extended_only=True)
                        elif plan == 'profile_facade_selection_callers':
                            selected = facade_selection_candidates(tail+chunk, cursor-len(tail))
                        elif plan == 'profile_user_service_owner':
                            selected = user_service_store_candidates(tail+chunk, cursor-len(tail))
                        elif plan == 'profile_signin_alternate_gate':
                            selected = (dict(rva=cursor-len(tail)+m.start(),
                                             kind='field_access_candidate',
                                             target='signin_config_31481_candidate',
                                             instruction_hex=m.group().hex())
                                        for m in re.finditer(rb'[\x80-\xbf]\x81\x14\x03\x00', tail+chunk))
                        elif plan == 'profile_signin_request_writers':
                            selected = (dict(rva=cursor-len(tail)+m.start(),
                                             kind='field_write_candidate',
                                             target='signin_pending_59c_set_candidate',
                                             instruction_hex=m.group().hex())
                                        for m in re.finditer(rb'\xc6[\x80-\x87]\x9c\x05\x00\x00\x01', tail+chunk))
                        elif plan == 'profile_load_tail_dispatch':
                            selected = profile_load_tail_candidates(tail+chunk, cursor-len(tail))
                        elif plan == 'profile_player_stop_slot_calls':
                            selected = (dict(rva=cursor-len(tail)+m.start(),
                                             kind='virtual_slot_candidate',
                                             target='player_stop_slot_170_candidate',
                                             instruction_hex=m.group().hex())
                                        for m in re.finditer(rb'\xff[\x90-\x97\xa0-\xa7]\x70\x01\x00\x00', tail+chunk))
                        elif plan == 'profile_player_stop_getter_calls':
                            selected = player_stop_getter_candidates(tail+chunk, cursor-len(tail))
                        elif plan == 'server_garage_scene_types':
                            selected = garage_scene_type_candidates(tail+chunk,cursor-len(tail))
                        elif plan == 'server_garage_collection_access':
                            selected = garage_collection_access_candidates(tail+chunk,cursor-len(tail))
                        else:
                            selected = candidates(tail+chunk, cursor-len(tail), targets, iats)
                        for candidate in selected:
                            evidence_end = candidate.get('evidence_end_rva', candidate['rva']+len(bytes.fromhex(candidate['instruction_hex'])))
                            if evidence_end <= cursor and cursor != begin:
                                continue
                            if len(matches) >= 64:
                                raise CaptureError('too many code candidates')
                            matches.append(candidate)
                        overlap = (176 if plan == 'profile_player_stop_getter_calls' else
                                   8 if plan == 'server_garage_scene_types' else
                                   160 if plan in ('profile_load_dispatch_callers', 'profile_load_slot_calls', 'profile_load_extended_dispatch', 'profile_facade_selection_callers') else
                                   64 if plan == 'profile_removal_subscriptions' else 6)
                        tail = (tail+chunk)[-overlap:]
                        cursor += size; scanned += size
                for candidate in matches:
                    rva = candidate['rva']
                    section = next((v for v in sections if v[0] <= rva < v[1]))
                    begin = max(section[0], rva-48); end = min(section[1], rva+80)
                    data = read_code(begin, end-begin)
                    windows.append(dict(**candidate, window_rva=begin, code_hex=data.hex(),
                                        size=len(data), sha256=hashlib.sha256(data).hexdigest()))
            else:
                for label, rva, size in wanted:
                    data = read_code(rva, size)
                    windows.append(dict(name=label, rva=rva, size=size, code_hex=data.hex(),
                                        sha256=hashlib.sha256(data).hexdigest()))
            for rva, expected in ANCHORS:
                if read_code(rva, len(expected)) != expected:
                    raise CaptureError('runtime code anchor changed during capture')
            if start_ticks(process) != started or not is_game(process):
                raise CaptureError('process changed during capture')
            after = os.fstat(executable.fileno())
            if (identity.st_ino, identity.st_size, identity.st_mtime_ns, identity.st_ctime_ns) != (
                    after.st_ino, after.st_size, after.st_mtime_ns, after.st_ctime_ns):
                raise CaptureError('executable changed during capture')
        finally:
            os.close(memory)
    return dict(schema=1, kind='profile-code-xref-candidates' if scan else 'fixed-profile-code-capture', read_only=True,
                captured_at=datetime.now(timezone.utc).isoformat(), executable_sha256=BUILD,
                bytes=sum(window['size'] for window in windows), windows=windows,
                scanned_bytes=scanned, plan=plan, instruction_boundaries='not-established',
                native_profile_switching='not-established')


def write_report(path, value):
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, 'w', encoding='utf-8') as stream:
        json.dump(value, stream, indent=2, sort_keys=True)
        stream.write('\n')


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='operation', required=True)
    sub.add_parser('inventory', help='list candidate game PIDs only; never opens process memory')
    for name, help_text in (('capture', 'capture a fixed named executable-code plan'),
                            ('scan', 'scan declared executable code for fixed named reference or argument candidates')):
        collect = sub.add_parser(name, help=help_text)
        collect.add_argument('--pid', required=True, type=int)
        collect.add_argument('--game', required=True, type=Path)
        collect.add_argument('--output', required=True, type=Path, help='NEW private report; parent must exist')
        collect.add_argument('--plan', choices=tuple(PLANS), help='fixed named code plan; no arbitrary addresses')
    args = parser.parse_args(argv)
    try:
        if args.operation == 'inventory':
            print(json.dumps(dict(candidate_pids=inventory(), memory_opened=False)))
        else:
            value = capture(args.pid, args.game, scan=args.operation == 'scan', plan=args.plan)
            write_report(args.output, value)
            print(json.dumps(dict(event='fixed_code_captured', bytes=value['bytes'], native_profile_switching='not-established')))
        return 0
    except (CaptureError, OSError, ValueError, struct.error) as error:
        print(json.dumps(dict(error='code_capture_refused',
                              reason=str(error) if isinstance(error, CaptureError) else 'input, permissions, or output unavailable',
                              message='Verify a running supported game, exact executable, readable matching code mappings, and a new output path. No native calls or writes were made.')), file=sys.stderr)
        return 2


if __name__ == '__main__':
    raise SystemExit(main())
