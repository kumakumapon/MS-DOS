"""Policy used by the real guest broker, including fragmented allocation and bounds."""
import ctypes as c
from pathlib import Path
import random
import subprocess
import unittest
ROOT=Path(__file__).resolve().parent
subprocess.run(['cc','-shared','-fPIC','-Wall','-Wextra','-Werror',str(ROOT/'services.c'),'-o',str(ROOT/'build/services-test.so')],check=True)
U=c.c_uint32
class Args(c.Structure):_fields_=[('argc',U),('args',(c.c_char*64)*8),('budget',U)]
class Block(c.Structure):_fields_=[('first',c.c_uint16),('pages',c.c_uint16)]
class Heap(c.Structure):_fields_=[('base',U),('limit',U),('block',Block*64)]
L=c.CDLL(str(ROOT/'build/services-test.so'))
L.k32_arguments.argtypes=[c.c_char_p,c.c_uint,c.POINTER(Args)]
L.k32_package_name.argtypes=[c.c_char_p]
L.k32_package_name.restype=c.c_char_p
L.k32_filename.argtypes=[c.c_char_p,c.c_uint,c.c_char_p]
L.k32_heap_init.argtypes=[c.POINTER(Heap),U,U]
L.k32_heap_find.argtypes=[c.POINTER(Heap),U,c.POINTER(U),c.POINTER(U),c.POINTER(U)]
L.k32_heap_release.argtypes=[c.POINTER(Heap),U,c.POINTER(U)]
L.k32_user_range.argtypes=[c.POINTER(U),U,U,c.c_int]
L.k32_user_access.argtypes=[c.POINTER(c.c_uint8),U,U,c.c_int]
L.loader_span.argtypes=[U,U,c.POINTER(U)]
L.loader_physical.argtypes=[U];L.loader_physical.restype=U
HOLE=U.in_dll(L,'loader_hole');HOLE_END=U.in_dll(L,'loader_hole_end')
class Services(unittest.TestCase):
 def test_managed_application_names(self):
  for path in (b'kgtimer.exe',b'B:\\APPS\\KGTIMER.EXE',b'a:/apps/KgTimer.Exe'):
   self.assertEqual(L.k32_package_name(path),b'KGTIMER.EXE')
  self.assertEqual(L.k32_package_name(b'B:kgnotes.exe'),b'KGNOTES.EXE')
  for path in (b'KXCSV001.EXE',b'b:\\APPS\\Kxcsv001.Exe'):
   self.assertEqual(L.k32_package_name(path),b'KXCSV001.EXE')
  for path in (b'KXCSV001.KGP',b'KXCSV01.EXE',b'KXCSV00_.EXE',b'KGTIMER.KGP',b'KGNOTES.TMP',b'KGTIMERX.EXE',b'KGTIMER.EXE/OTHER.EXE',b''):
   self.assertIsNone(L.k32_package_name(path))
 def span(self,at,n):
  p=U();return (p.value if L.loader_span(at,n,c.byref(p)) else None)
 def test_window_translation_without_budget_is_identity(self):
  HOLE.value=HOLE_END.value=0
  for at,n in ((0,1),(0,0x400000),(0x3fd000,4096),(0x3ffffe,2),(0x400000,0)):self.assertEqual(self.span(at,n),at)
  for at,n in ((0x400001,0),(0,0x400001),(0x3fffff,2),(0xffffffff,2)):self.assertIsNone(self.span(at,n),(at,n))
 def test_window_translation_with_a_hole(self):
  # 64 KiB image+heap, a hole, then 16 KiB of stack and the info page: window pages
  # [0,16) stay, [16,0x3f9) vanish, [0x3f9,0x400) follow immediately after page 15.
  HOLE.value,HOLE_END.value=0x10000,0x3f9000
  self.assertEqual(self.span(0,0x10000),0)
  self.assertEqual(self.span(0xfffe,2),0xfffe)
  self.assertEqual(self.span(0x3f9000,0x7000),0x10000)
  self.assertEqual(self.span(0x3fd000,4096),0x14000)
  self.assertEqual(self.span(0x3fffff,1),0x16fff)
  self.assertEqual(L.loader_physical(0x3f9000),0x10000)
  for at,n in ((0x10000,1),(0xffff,2),(0x3f8fff,1),(0x3f8ffe,3),(0x20000,0x1000),(0x3f8000,0x2000),(0xf000,0x3f9000)):self.assertIsNone(self.span(at,n),(hex(at),n))
  # Two distinct reachable bytes never share a physical byte.
  seen={}
  for page in list(range(16))+list(range(0x3f9,0x400)):
   p=self.span(page*4096,4096);self.assertNotIn(p,seen);seen[p]=page
  self.assertEqual(sorted(seen),[i*4096 for i in range(16+7)])
  HOLE.value=HOLE_END.value=0
 def test_arguments(self):
  a=Args();s=b' /T ARGS32.EXE "two words" three'
  self.assertEqual(L.k32_arguments(s,len(s),c.byref(a)),0)
  self.assertEqual(a.argc,3);self.assertEqual(a.budget,64)
  self.assertEqual([bytes(a.args[i]).split(b'\0')[0] for i in range(3)],[b'ARGS32.EXE',b'two words',b'three'])
  for s in [b'',b' /T',b'A "unclosed',b'A '+b'x'*64,b'A '+b'b '*8,b'A\x00B',b'x'*127]:
   self.assertNotEqual(L.k32_arguments(s,len(s),c.byref(a)),0,s)
 def test_filename_policy(self):
  out=c.create_string_buffer(16)
  for s in [b'file.txt',b'A',b'12345678.123',b'A_$-0.X']:
   self.assertEqual(L.k32_filename(s,len(s),out),1);self.assertEqual(out.value,b'A:\\'+s.upper())
  for s in [b'',b'.',b'..',b'../X',b'A:FILE',b'\\FILE',b'CON',b'con.txt',b'COM1.X',b'LPT9',b'CLOCK$',b'A..B',b'A.',b'ABCDEFGHI',b'A.ABCD',b'A\x00X',b'A*',b'A B']:
   self.assertEqual(L.k32_filename(s,len(s),out),0,s)
 def test_preserve_large_hole(self):
  h=Heap();L.k32_heap_init(c.byref(h),0x802000,0x80c000)
  # Two holes of six and two pages, with out-of-order live records.
  h.block[0]=Block(11,1);h.block[1]=Block(8,1)
  for n,expected in [(2,9),(6,2)]:
   slot,at,pages=U(),U(),U()
   self.assertEqual(L.k32_heap_find(c.byref(h),n*4096,c.byref(slot),c.byref(at),c.byref(pages)),0)
   self.assertEqual(at.value,0x800000+expected*4096)
   h.block[slot.value]=Block(expected,n)
 def test_fragmented_heap(self):
  h=Heap();L.k32_heap_init(c.byref(h),0x802000,0xbfd000);rng=random.Random(386)
  for _ in range(2000):
   live=[i for i,b in enumerate(h.block) if b.pages]
   if live and rng.random()<.45:
    b=h.block[rng.choice(live)];slot=U();self.assertEqual(L.k32_heap_release(c.byref(h),0x800000+b.first*4096,c.byref(slot)),0);h.block[slot.value].pages=0
   else:
    slot,at,pages=U(),U(),U();n=rng.randint(1,64)*4096-rng.randint(0,4095)
    err=L.k32_heap_find(c.byref(h),n,c.byref(slot),c.byref(at),c.byref(pages))
    if not err:
     self.assertEqual(at.value%4096,0);self.assertGreaterEqual(at.value,h.base);self.assertLessEqual(at.value+pages.value*4096,h.limit)
     for b in h.block:
      first=0x800000+b.first*4096
      if b.pages:self.assertFalse(at.value<first+b.pages*4096 and first<at.value+pages.value*4096)
     h.block[slot.value]=Block((at.value-0x800000)>>12,pages.value)
    else:self.assertEqual(err,-12)
  slot,at,pages=U(),U(),U()
  for n in [0,0xffffffff]:self.assertEqual(L.k32_heap_find(c.byref(h),n,c.byref(slot),c.byref(at),c.byref(pages)),-22)
  self.assertEqual(L.k32_heap_release(c.byref(h),0x800000,c.byref(slot)),-22)
  live=[b for b in h.block if b.pages]
  if live:self.assertEqual(L.k32_heap_release(c.byref(h),0x800000+live[0].first*4096+1,c.byref(slot)),-22)
 def test_range_permissions(self):
  m=(U*1024)();m[0]=5;m[1]=0x1007;m[1021]=0x3fd005;m[1023]=0x3ff007
  for at,n,write,ok in [(0x800000,4096,0,1),(0x800000,1,1,0),(0x800fff,2,0,1),(0x801fff,2,1,0),(0xbfd000,4096,0,1),(0xbfd000,1,1,0),(0xbfffff,2,0,0),(0xffffffff,2,1,0),(0x10000,1,0,0),(0xffffffff,0,1,1)]:
   self.assertEqual(L.k32_user_range(m,at,n,write),ok,(at,n,write))
 def test_compact_permissions_match_hardware_ptes(self):
  rng=random.Random(38632);pt=(U*1024)();flags=(c.c_uint8*1024)()
  for i in range(1024):
   access=rng.choice([0,0,5,7]);flags[i]=access;pt[i]=(i*4096|access) if access else 0
  cases=[(0x800000,1,0),(0xbfffff,2,1),(0xffffffff,2,1),(0x10000,1,0),(0xffffffff,0,1)]
  cases += [(rng.randrange(0x7ff000,0xc01000),rng.randrange(0,20000),rng.randrange(2)) for _ in range(10000)]
  for at,n,write in cases:self.assertEqual(L.k32_user_access(flags,at,n,write),L.k32_user_range(pt,at,n,write),(at,n,write))
if __name__=='__main__':unittest.main()
