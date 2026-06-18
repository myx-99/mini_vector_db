import uvicorn, sys, os
sys.path.insert(0, r"C:\Users\Administrator\Desktop\minisql")
os.environ["MINISQL_BIN"] = r"C:\Users\Administrator\Desktop\minisql\build_msys\build\bin\main.exe"
os.environ["PATH"] = r"C:\msys64\mingw64\bin;C:\msys64\usr\bin;C:\Users\Administrator\Desktop\minisql\build_msys\build\bin;C:\Users\Administrator\Desktop\minisql\build_msys\build\glog-build;" + os.environ.get("PATH", "")

from backend.main import app
print("Vector routes:", [r.path for r in app.routes if "vector" in r.path])
print("Starting on port 8001...")
uvicorn.run(app, host="0.0.0.0", port=8001, log_level="info")
