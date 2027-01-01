# Проверка обогревателя Xiaomi zhimi.heater.ma2a по локальной сети
import hashlib, json, random, socket, struct
from getpass import getpass
from Crypto.Cipher import AES
from Crypto.Util.Padding import pad, unpad

PORT = 54321


def md5(data):
    return hashlib.md5(data).digest()


def send(ip, token, method, params):
    key = md5(token)
    iv = md5(key + token)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.settimeout(5)
        # 1. Приветствие: обогреватель отвечает своим номером и временем
        s.sendto(bytes.fromhex("21310020") + b"\xff" * 28, (ip, PORT))
        hello = s.recv(1024)
        device_id = hello[8:12]
        stamp = struct.unpack(">I", hello[12:16])[0] + 1
        # 2. Шифруем команду токеном и отправляем
        cmd_id = random.randint(1, 9999)
        text = json.dumps({"id": cmd_id, "method": method, "params": params}).encode()
        data = AES.new(key, AES.MODE_CBC, iv).encrypt(pad(text, 16))
        head = struct.pack(">HHI", 0x2131, 32 + len(data), 0) + device_id + struct.pack(">I", stamp)
        s.sendto(head + md5(head + token + data) + data, (ip, PORT))
        # 3. Расшифровываем ответ
        answer = s.recv(4096)
    plain = unpad(AES.new(key, AES.MODE_CBC, iv).decrypt(answer[32:]), 16)
    reply = json.loads(plain.rstrip(b"\x00"))
    if "error" in reply:
        raise RuntimeError(reply["error"])
    return reply["result"]


def status(ip, token):
    ask = [{"did": "on", "siid": 2, "piid": 1},
           {"did": "target", "siid": 2, "piid": 5},
           {"did": "room", "siid": 4, "piid": 7}]
    r = {(x["siid"], x["piid"]): x.get("value") for x in send(ip, token, "get_properties", ask)}
    print("On:", r.get((2, 1)), "| Room:", r.get((4, 7)), "| Target:", r.get((2, 5)))


def power(ip, token, on):
    r = send(ip, token, "set_properties", [{"did": "on", "siid": 2, "piid": 1, "value": on}])
    print("OK" if r[0].get("code") == 0 else f"Heater refused: {r}")


def main():
    ip = input("IP: ").strip()
    while True:
        try:
            token = bytes.fromhex(getpass("Token (not shown): ").strip())
        except ValueError:
            token = b""
        if len(token) == 16:
            break
        print("Token must be 32 characters: 0-9 and a-f. Try again.")
    while True:
        cmd = input("status / on / off / exit: ").strip().lower()
        try:
            if cmd == "status":
                status(ip, token)
            elif cmd in ("on", "off"):
                power(ip, token, cmd == "on")
            elif cmd == "exit":
                break
        except socket.timeout:
            print("No answer: check the IP, the Wi-Fi network and the token.")
        except ValueError:
            print("Cannot decrypt the answer: check the token.")
        except Exception as e:
            print("Error:", e)


if __name__ == "__main__":
    main()
