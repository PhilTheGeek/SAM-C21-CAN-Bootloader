import socket
import unittest
import zlib

import upload as u


class Bus:
    def __init__(self, error=0):
        self.requests = []
        self.error = error

    def settimeout(self, seconds):
        pass

    def send(self, frame):
        ident, length, payload = u.FRAME.unpack(frame)
        assert (ident, length) == (0x600, 8)
        op, data = u.WORDS.unpack(payload)
        self.requests.append((op, data))
        status = {0: 24320, 2: self.error}.get(op, 0)
        self.reply = u.FRAME.pack(0x580, 8, u.WORDS.pack(op, status))

    def recv(self, length):
        if len(self.requests) == 3:
            raise socket.timeout
        return self.reply


class UploadTest(unittest.TestCase):
    image = u.WORDS.pack(0x20001000, 0x2009) + bytes(range(255))

    def test_transfer(self):
        bus = Bus()
        u.upload(bus, self.image)
        hello, begin, lost, *words, end = bus.requests
        self.assertEqual(hello, (0, 0x314e4143))
        self.assertEqual(begin, (0x314e4143, len(self.image)))
        self.assertEqual(lost, words[0])
        result = bytearray()
        for addr, value in words:
            self.assertEqual(addr, 0x2000 + len(result))
            result.extend(value.to_bytes(4, 'little'))
        self.assertEqual(result, self.image + b'\xff')
        self.assertEqual(end, (2, zlib.crc32(self.image)))

    def test_rejected_before_erase(self):
        for image in (b'', bytes(32), self.image + bytes(24320),
                      u.WORDS.pack(0x20002000, 0x2009) + bytes(4)):
            bus = Bus()
            with self.assertRaises(ValueError):
                u.upload(bus, image)
            self.assertTrue(all(op == 0 for op, _ in bus.requests))

    def test_crc_failure(self):
        with self.assertRaisesRegex(ValueError, 'CRC'):
            u.upload(Bus(3), self.image)


class BenchTest(unittest.TestCase):
    def test_reject_then_boot(self):
        import bench
        import contextlib
        import io

        class ProbeBus(Bus):
            def send(self, frame):
                super().send(frame)
                op, _ = self.requests[-1]
                if op == 0:
                    self.reply = u.FRAME.pack(0x580, 8, u.WORDS.pack(0, 57088))
                if op == 2:
                    self.error = 0

            def recv(self, length):
                reply = super().recv(length)
                if self.requests[-1][0] == 2:
                    self.reply = u.FRAME.pack(0x581, 8, b'BOOT\x00\x20\x00\x00')
                return reply

        bus = ProbeBus(3)
        image = UploadTest.image + b'\x00'
        with contextlib.redirect_stdout(io.StringIO()):
            bench.run(bus, image)
        crc = zlib.crc32(image + b'\x7e')
        self.assertEqual([n for op, n in bus.requests if op == 2], [crc ^ 1, crc])


class SocketConfigTest(unittest.TestCase):
    def test_standard_reply_filter(self):
        import struct
        from unittest.mock import Mock
        bus = Mock()
        u.configure_bus(bus, 'can0')
        bus.setsockopt.assert_called_once_with(
            socket.SOL_CAN_RAW, socket.CAN_RAW_FILTER,
            struct.pack('=II', 0x580, 0xC00007FF))
        bus.bind.assert_called_once_with(('can0',))
