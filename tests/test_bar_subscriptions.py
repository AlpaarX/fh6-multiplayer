import struct
import unittest
from tools import observe_bar_subscriptions as bar


class BarSubscriptionsTests(unittest.TestCase):
    def fixture(self):
        self.memory={};self.reads=[]
        def put(at,value):self.memory[at]=struct.pack('<Q',value)
        self.put=put
        def vector(at,storage,values):
            put(at,storage);put(at+8,storage+len(values)*8);put(at+16,storage+len(values)*8)
            for i,v in enumerate(values):put(storage+i*8,v)
        put(bar.BASE+0xA882A18,0x10000);put(0x10008,0x20000);put(0x20148,0x30000)
        put(bar.BASE+0x6D38988,0x10);put(bar.BASE+0x6D38990,0x11)
        put(0x30058,0x110000);put(0x30080,1)
        vector(0x30068,0x120000,[0x130000,0x130000,0x140000,0x140000])
        put(0x130010,0x10);put(0x130018,0);put(0x140010,0x11);put(0x140018,0)
        vector(0x30090,0x40000,[0x50000]);vector(0x50050,0x60000,[0x70000]);vector(0x70038,0x80000,[0x90000])
        for current,vtable,offset,next_value in ((0x90000,0x6E19140,0x40,0xA0000),
                (0xA0000,0x6E19A80,0x40,0xB0000),(0xB0000,0x6C178A0,0x78,0xC0000)):
            put(current,bar.BASE+vtable);put(current+offset,next_value)
        put(0xC0000,bar.BASE+0x6D41870);put(0xC0008,0xD0000)
        put(0xD0000,bar.BASE+0x6D3B310);put(0xD00F0,0xE0000);put(0xE0000,0xF0000)
        put(0xF0000,bar.BASE+0x6C16B58);put(0xF0008,0x20000)
        def read(at,size):
            self.assertEqual(size,8);self.reads.append(at);return self.memory[at]
        return read

    def test_typed_registered_owner_without_reading_currency_or_identity(self):
        result=bar.locate(self.fixture())
        self.assertEqual((result['state'],result['bar_owners'],result['typed_wrappers']),('found',1,3))
        self.assertEqual(set(self.reads),set(self.memory))
        self.assertNotIn(0xD0080,self.reads);self.assertNotIn(0xD0078,self.reads)
        self.assertEqual(result['bytes'],16*len(self.memory))

    def test_wrong_typed_owner_is_refused(self):
        read=self.fixture();self.put(0xD0000,bar.BASE+0x6D3B350)
        with self.assertRaisesRegex(ValueError,'type differs'):bar.locate(read)

    def test_other_service_owner_is_refused(self):
        read=self.fixture();self.put(0xF0008,0x20008)
        with self.assertRaisesRegex(ValueError,'ownership differs'):bar.locate(read)

    def test_oversized_vector_is_refused_before_element_reads(self):
        read=self.fixture();self.put(0x30098,0x40000+8*(bar.MAX_EVENTS+1));self.put(0x300A0,0x40000+8*(bar.MAX_EVENTS+1))
        with self.assertRaisesRegex(ValueError,'bounded'):bar.locate(read)
        self.assertNotIn(0x40000,self.reads)

    def test_unknown_wrapper_is_not_followed(self):
        read=self.fixture();self.put(0x90000,bar.BASE+0x6D3B310)
        result=bar.locate(read);self.assertEqual(result['state'],'unavailable')
        self.assertNotIn(0x90040,self.reads)

    def test_wrapper_cycle_cannot_report_page_absence(self):
        read=self.fixture();self.put(0xA0040,0x90000)
        with self.assertRaisesRegex(ValueError,'cycle'):bar.locate(read)

    def test_wrapper_depth_exhaustion_cannot_report_page_absence(self):
        read=self.fixture()
        for i in range(7):
            self.put(0x90000+i*0x10000,bar.BASE+0x6E19140)
            self.put(0x90040+i*0x10000,0xA0000+i*0x10000)
        with self.assertRaisesRegex(ValueError,'depth bound'):bar.locate(read)

    def test_changing_structure_is_reported_unstable(self):
        read=self.fixture();count={}
        def changing(at,size):
            count[at]=count.get(at,0)+1
            if at==0xD0000 and count[at]>1:return bytes(8)
            return read(at,size)
        self.assertEqual(bar.locate(changing)['state'],'unstable')

    def test_existing_garage_owner_and_collection_types_without_car_records(self):
        read=self.fixture()
        self.put(bar.BASE+0x706D100,0x10)
        self.put(0xC0000,bar.BASE+0x707CEA8);self.put(0xD0000,bar.BASE+0x7043360)
        self.put(0xD0470,0xF0000);self.put(0xD0478,0xEFFF0);self.put(0xEFFF0,bar.BASE+0x6C174B0)
        self.put(0xD03E0,0xAABBCCDD11220177)
        for offset,pointer,kind in ((0x4D0,0x150000,0x7031DB0),(0x4C8,0x160000,0x6C2CE28),
                                    (0x528,0x170000,0x7023FA0),(0x4C0,0x180000,0x7040000)):
            self.put(0xD0000+offset,pointer);self.put(pointer,bar.BASE+kind)
        result=bar.locate(read,plan='garage')
        self.assertEqual(result['state'],'found');self.assertEqual(result['page_owners'],1)
        self.assertEqual(result['page_types'][0]['display_collection_type_rva'],0x7031DB0)
        self.assertTrue(result['page_types'][0]['native_active'])
        self.assertFalse(result['ui_values_read']);self.assertTrue(result['read_only'])
        self.assertNotIn(0x150008,self.reads);self.assertNotIn(0x160008,self.reads)
        # The registry may still contain a retained page after native
        # deactivation. Interpret only its lifecycle byte, ignoring adjacent flags.
        self.put(0xD03E0,0xAABBCCDD11220077)
        inactive=bar.locate(read,plan='garage')
        self.assertEqual(inactive['state'],'found')
        self.assertFalse(inactive['page_types'][0]['native_active'])
        self.assertFalse(inactive['ui_values_read'])
        self.assertNotIn(0xD0080,self.reads);self.assertNotIn(0xD0078,self.reads)

    def test_generic_page_subscription_is_not_followed_as_garage(self):
        read=self.fixture();self.put(bar.BASE+0x706D100,0x10);self.put(0xC0000,bar.BASE+0x707CEA8)
        self.put(bar.BASE+0x6D3B310+0x18,bar.BASE+0x1000)
        self.assertEqual(bar.locate(read,plan='garage')['state'],'unavailable')
        self.assertNotIn(0xD0470,self.reads)

    def test_group_item_types_follow_only_verified_collection_and_bounded_storage(self):
        read=self.fixture();self.put(bar.BASE+0x706D100,0x10)
        self.put(0xC0000,bar.BASE+0x707CEA8);self.put(0xD0000,bar.BASE+0x7043360)
        self.put(0xD0470,0xF0000);self.put(0xD0478,0xEFFF0);self.put(0xEFFF0,bar.BASE+0x6C174B0)
        self.put(0xD03E0,0x100)
        for offset in (0x4D0,0x4C8,0x4C0):self.put(0xD0000+offset,0)
        for at,value in ((0xD0528,0x170000),(0x170000,bar.BASE+0x7023FA0),
                         (0x170028,bar.BASE+0x7024020),(0x170048,0x190000),
                         (bar.BASE+0x7024058,bar.BASE+0x4DAC00),(bar.BASE+0x7024068,bar.BASE+0x4EB450),
                         (0x190028,2),(0x190020,0x1A0000),(0x1A0020,0x1B0000),
                         (0x1B0000,0x1C0000),(0x1B0008,0x1D0000),
                         (0x1C0000,bar.BASE+0x7000000),(0x1D0000,bar.BASE+0x7000000)):self.put(at,value)
        result=bar.locate(read,plan='garage',group_items=True)
        self.assertEqual(result['page_types'][0]['group_item_type_rvas'],[0x7000000])
        self.assertEqual(result['page_types'][0]['group_structural_count'],2)
        self.assertNotIn(0x1C0008,self.reads)
        self.put(0x190028,129)
        with self.assertRaisesRegex(ValueError,'bound exceeded'):bar.locate(read,plan='garage',group_items=True)
