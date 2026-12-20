import struct
import unittest

from tools.recording.commands import command_records


BUILD = '52618caec8c835bda88ce34c17aa6214ef3f7f84'


def varuint(value):
    result = bytearray()
    while value > 127:
        result.append((value & 127) | 128)
        value >>= 7
    result.append(value)
    return bytes(result)


class PlinkoCommandsTest(unittest.TestCase):
    def test_result_and_following_command_boundaries(self):
        for path in (None, 0, 0x8001, 65535):
            with self.subTest(path=path):
                payout = [0] * 10
                payout[7] = 500 if path is not None else 0
                data = bytes([1, 61]) + varuint(300) + bytes([path is not None])
                if path is not None:
                    data += struct.pack('<H', path)
                data += b''.join(map(varuint, payout)) + bytes([2, 6])
                decoded = command_records(data, BUILD, 'server-to-client')
                self.assertTrue(decoded['complete'])
                self.assertEqual(decoded['records'][0]['commandName'], 'plinko_result')
                self.assertEqual(decoded['records'][0]['values'], [300, path] + payout)
                self.assertEqual(decoded['records'][1]['commandName'], 'warp_end')

    def test_request_keeps_roll_and_chip_descriptor(self):
        data = bytes([1, 12]) + varuint(300) + bytes([75, 7, 2, 27])
        decoded = command_records(data, BUILD, 'client-to-server')
        self.assertTrue(decoded['complete'])
        self.assertEqual(decoded['records'][0]['commandName'], 'plinko')
        self.assertEqual(decoded['records'][0]['values'][0], 300)
        self.assertEqual(decoded['records'][1]['commandName'], 'initialize')


if __name__ == '__main__':
    unittest.main()
