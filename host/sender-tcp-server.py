import socket
import threading
import time
import subprocess
from collections import deque
import psutil
# 這裡假設您有一個 function 或 class 可以提供最新的系統指標數據，取代舊的 serial data collection
# 您可能需要在這裡整合或呼叫 collector.py 的邏輯來獲取這些數據。

HOST = '0.0.0.0'  # 監聽所有介面 (允許來自同一網路的 RP2040 連線)
PORT = 8080       # 設定 TCP Server Port

# 全局變數或類別來儲存最新的系統指標數據 (取代 serial 的讀取機制)
SYSTEM_METRICS = {
    "CPU": 0.0,
    "RAM": 0.0,
    "DISK": 0.0,
    "TEMP": -99.0
}

def get_system_metrics():
    """
    收集樹莓派真實系統指標數據
    """
    try:
        # CPU 使用率 (百分比)
        cpu = psutil.cpu_percent(interval=0.1)
        
        # RAM 使用率 (百分比)
        mem = psutil.virtual_memory()
        ram = mem.percent
        
        # 磁碟使用率 (百分比)
        disk = psutil.disk_usage('/').percent
        
        # CPU 溫度 (攝氏)
        try:
            temp_output = subprocess.check_output(['vcgencmd', 'measure_temp'], text=True)
            temp = float(temp_output.strip().replace('temp=', '').replace("'C", ''))
        except:
            temp = -99.0  # 無法讀取溫度時顯示 N/A
        
        return {
            "CPU": round(cpu, 1),
            "RAM": round(ram, 1),
            "DISK": round(disk, 1),
            "TEMP": round(temp, 1)
        }
    except Exception as e:
        print(f"[ERROR] Failed to get metrics: {e}")
        return {
            "CPU": 0.0,
            "RAM": 0.0,
            "DISK": 0.0,
            "TEMP": -99.0
        }

def handle_client(conn, addr):
    """處理每個新連線的客戶端請求"""
    print(f"\n[+] 新客戶端已連接: {addr}")
    try:
        # 由於我們設計成 Data Push 模型，Server 會主動向 Client 發送數據。
        # 但這裡先保持監聽模式，等待 Client 的 'GET_DATA' 指令 (如果使用請求/響應模式)。

        while True:
            # 在此範例中，我們將數據推送到連線的 RP2040 客戶端，模擬持續傳輸。
            metrics = get_system_metrics()
            
            # 格式化成目標的 Key:Value|... \n 協議
            data_string = (
                f"CPU:{metrics['CPU']}|RAM:{metrics['RAM']}|DISK:{metrics['DISK']}|TEMP:{metrics['TEMP']}\n"
            )
            
            conn.sendall(data_string.encode('utf-8'))
            print(f"  -> 成功推送數據給 {addr}: {data_string.strip()}")
            time.sleep(2) # 每隔 2 秒推送一次更新
            
    except ConnectionResetError:
        print(f"\n[-] 客戶端連接意外斷開: {addr}")
    except Exception as e:
        print(f"\n[!] 處理客戶端發生錯誤: {e}")
    finally:
        conn.close()
        print(f"[+] 連線已關閉: {addr}")


def start_tcp_server():
    """啟動 TCP Socket Server"""
    server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    # 允許重複綁定，避免在重啟時發生 Address already in use 的錯誤
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    
    try:
        server.bind((HOST, PORT))
        server.listen()
        print("==============================================")
        print(f"✅ TCP Server 已成功啟動！正在監聽 {HOST}:{PORT}")
        print("請確保 RP2040 端設定為 TCP Client 連線到此位址。")
        print("==============================================")

        while True:
            # 阻塞等待新連線
            conn, addr = server.accept()
            
            # 為每個連接啟動一個新的執行緒，以便能同時處理多個客戶端
            client_thread = threading.Thread(target=handle_client, args=(conn, addr))
            client_thread.daemon = True # 設置為守護執行緒，主程式退出時自動退出子執行緒
            client_thread.start()

    except OSError as e:
        print(f"❌ 啟動伺服器失敗：請檢查端口 {PORT} 是否已被占用。錯誤信息: {e}")
    except KeyboardInterrupt:
        print("\n[!] 收到終止信號，正在關閉伺服器...")
    finally:
        server.close()

if __name__ == "__main__":
    # 在實際應用中，您應該在此處加入錯誤重試機制 (retry)
    start_tcp_server()