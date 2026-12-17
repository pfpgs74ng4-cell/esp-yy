import sys, posixpath, os, ipaddress, subprocess, json
from pathlib import Path
import requests
from PySide6.QtCore import Qt, QObject, Signal, QThread
from PySide6.QtWidgets import *


def read_pc_network():
    if sys.platform != 'win32': raise RuntimeError('Automatic network detection requires Windows.')
    script = r"""
$ErrorActionPreference='Stop'
[Console]::OutputEncoding=[System.Text.UTF8Encoding]::new($false)
$all=@(Get-NetIPAddress -AddressFamily IPv4 | Select-Object -ExpandProperty IPAddress)
$configs=@(Get-NetIPConfiguration | Where-Object {$_.IPv4Address -and $_.IPv4DefaultGateway})
$wifi=@($configs | Where-Object {$_.NetAdapter.NdisPhysicalMedium -in @(1,9) -or $_.NetAdapter.PhysicalMediaType -match '802.11|Wireless'})
if ($wifi.Count) {$c=$wifi[0]} else {$c=$configs | Sort-Object { (Get-NetIPInterface -InterfaceIndex $_.InterfaceIndex -AddressFamily IPv4).InterfaceMetric } | Select-Object -First 1}
if (!$c) {throw 'No active IPv4 adapter with default gateway'}
$a=$c.IPv4Address | Select-Object -First 1
$dns=@((Get-DnsClientServerAddress -InterfaceIndex $c.InterfaceIndex -AddressFamily IPv4).ServerAddresses)
$ssid=''
if ($wifi.Count) {
  $profile=Get-NetConnectionProfile -InterfaceIndex $c.InterfaceIndex -ErrorAction SilentlyContinue | Select-Object -First 1
  if ($profile) {$ssid=$profile.Name}
  $lines=netsh wlan show interfaces
  $match=@($lines | Where-Object {$_ -match '^\s*SSID\s*:'})
  if ($match.Count -eq 1) {$ssid=($match[0] -split ':',2)[1].Trim()}
}
@{local_ips=$all;ip=$a.IPAddress;prefix=$a.PrefixLength;gateway=($c.IPv4DefaultGateway | Select-Object -First 1).NextHop;dns=($dns | Select-Object -First 1);ssid=$ssid;adapter=$c.InterfaceAlias} | ConvertTo-Json -Compress
"""
    result=subprocess.run(['powershell.exe','-NoProfile','-NonInteractive','-Command',script],capture_output=True,timeout=15,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
    if result.returncode: raise RuntimeError(result.stderr.decode('utf-8',errors='replace').strip() or 'PowerShell failed')
    data=json.loads(result.stdout.decode('utf-8-sig')); data['dns']=data.get('dns') or ''; return data

class Worker(QThread):
    done = Signal(object)
    failed = Signal(str)
    def __init__(self, fn):
        super().__init__(); self.fn=fn
    def run(self):
        try: self.result=self.fn(); self.err=None
        except Exception as e: self.err=str(e)

class Manager(QMainWindow):
    def __init__(self):
        super().__init__(); self.setWindowTitle('Yuanyuan File Manager V0.4'); self.resize(1200,680); self.path='/'; self.base=None; self.worker=None
        root=QWidget(); self.setCentralWidget(root); outer=QHBoxLayout(root); splitter=QSplitter(Qt.Horizontal); outer.addWidget(splitter); left=QWidget(); splitter.addWidget(left); layout=QVBoxLayout(left)
        title=QLabel('YUANYUAN  /  File Manager'); title.setStyleSheet('font-size:24px;font-weight:bold;padding:12px;color:#245779'); layout.addWidget(title)
        bar=QHBoxLayout(); self.ip=QLineEdit(); self.ip.setPlaceholderText('ESP32 IP address'); bar.addWidget(QLabel('Device IP')); bar.addWidget(self.ip); bar.addWidget(QLabel('Port 8080')); self.buttons=[]
        self.btn(bar,'Connect',self.connect_device); layout.addLayout(bar)
        bar=QHBoxLayout(); self.btn(bar,'Up',self.up); self.btn(bar,'Refresh',lambda:self.browse(self.path)); self.btn(bar,'Upload',self.upload); self.btn(bar,'Download',self.download); self.btn(bar,'Edit',self.edit); self.btn(bar,'Delete',self.delete); bar.addStretch(); layout.addLayout(bar)
        self.address=QLineEdit('/'); self.address.returnPressed.connect(lambda:self.browse(self.address.text())); layout.addWidget(self.address)
        self.table=QTreeWidget(); self.table.setHeaderLabels(['Name','Type','Size (bytes)']); self.table.setColumnWidth(0,300); self.table.setSelectionMode(QAbstractItemView.ExtendedSelection); self.table.itemDoubleClicked.connect(self.open_item); layout.addWidget(self.table)
        self.log=QPlainTextEdit(); self.log.setReadOnly(True); self.log.setMaximumHeight(100); layout.addWidget(self.log); self.setAcceptDrops(True); splitter.addWidget(self.command_panel()); splitter.setSizes([820,380])
        self.read_network(); self.statusBar().showMessage('Not connected'); self.setStyleSheet('QPushButton {padding:7px 14px;} QLineEdit {padding:7px;} QTreeWidget {font-size:14px;} QHeaderView::section {padding:8px;}')
    def command_panel(self):
        panel=QWidget(); layout=QVBoxLayout(panel)
        heading=QLabel('Wi-Fi Setup'); heading.setStyleSheet('font-size:22px;font-weight:bold;color:#245779'); layout.addWidget(heading)
        layout.addWidget(QLabel('Generate Wi-Fi configuration for ESP Console.'))
        wifi=QGroupBox('Wi-Fi configuration (next boot)'); form=QFormLayout(wifi)
        self.ssid=QLineEdit(); self.password=QLineEdit(); self.password.setEchoMode(QLineEdit.Normal)
        form.addRow('SSID',self.ssid); form.addRow('Password',self.password)
        self.mode=QComboBox(); self.mode.addItems(['dhcp','static']); form.addRow('Mode',self.mode)
        self.local_ips=set(); self.network_ready=False; self.networker=None
        self.network_label=QLabel('Reading PC network…'); self.network_label.setWordWrap(True); form.addRow(self.network_label)
        refresh=QPushButton('Read PC network'); refresh.clicked.connect(self.read_network); form.addRow(refresh)
        self.ipfields=[]
        for label in ['IP','Netmask','Gateway','DNS']:
            field=QLineEdit(); field.setEnabled(False); self.ipfields.append(field); form.addRow(label,field)
        self.mode.currentTextChanged.connect(lambda mode:[f.setEnabled(mode=='static') for f in self.ipfields])
        b=QPushButton('Generate Wi-Fi command'); b.clicked.connect(self.make_wifi); form.addRow(b); layout.addWidget(wifi)
        layout.addWidget(QLabel('Generated command'))
        self.command=QPlainTextEdit(); self.command.setReadOnly(True); self.command.setMaximumHeight(85); self.command.setStyleSheet('font-family:Consolas,monospace'); layout.addWidget(self.command)
        row=QHBoxLayout(); b=QPushButton('Copy command'); b.clicked.connect(self.copy_command); row.addWidget(b); b=QPushButton('Clear'); b.clicked.connect(self.command.clear); row.addWidget(b); layout.addLayout(row)
        layout.addWidget(QLabel('Copy only — commands are not sent automatically.')); layout.addStretch()
        scroll=QScrollArea(); scroll.setWidgetResizable(True); scroll.setWidget(panel); return scroll
    def read_network(self):
        if self.networker and self.networker.isRunning(): return
        self.network_ready=False
        self.network_label.setText('Reading PC network…')
        self.command.clear()
        self.networker=Worker(read_pc_network)
        worker=self.networker
        def complete():
            if worker.err:
                self.network_label.setText('Network detection failed: '+worker.err)
                return
            data=worker.result
            self.local_ips=set(data['local_ips']); self.network_ready=True
            self.network_label.setText('PC: '+data['ip']+' / '+data['adapter'])
            if data['ssid']: self.ssid.setText(data['ssid'])
            net=ipaddress.IPv4Network(data['ip']+'/'+str(data['prefix']),strict=False)
            excluded=self.local_ips | {data['gateway'],data['dns']}
            candidate=''
            for addr in range(int(net.broadcast_address)-1,max(int(net.network_address),int(net.broadcast_address)-257),-1):
                if str(ipaddress.IPv4Address(addr)) not in excluded:
                    candidate=str(ipaddress.IPv4Address(addr)); break
            for field,value in zip(self.ipfields,[candidate,str(net.netmask),data['gateway'],data['dns']]): field.setText(value)
            self.network_label.setText(self.network_label.text()+' (candidate IP not checked for conflicts)')
        worker.finished.connect(complete); worker.start()
    def set_command(self,cmd):
        self.command.setPlainText(cmd)
    def copy_command(self):
        cmd=self.command.toPlainText()
        if cmd:
            QApplication.clipboard().setText(cmd); self.statusBar().showMessage('Command copied',3000)
    def quote_arg(self,value):
        if any(ord(c)<32 or ord(c)==127 for c in value): raise ValueError('Control characters are not supported.')
        return '"'+value.replace('\\','\\\\').replace('"','\\"')+'"' if not value or any(c.isspace() or c in '\"\\' for c in value) else value
    def make_wifi(self):
        self.command.clear()
        ssid=self.ssid.text(); password=self.password.text(); mode=self.mode.currentText()
        if not 1<=len(ssid.encode('utf-8'))<=32 or len(password.encode('utf-8'))>64: return self.error('SSID: 1–32 bytes; password: at most 64 bytes.')
        try:
            args=['wifi','set',self.quote_arg(ssid),self.quote_arg(password),mode]
            if mode=='static':
                args.extend(str(ipaddress.IPv4Address(f.text().strip())) for f in self.ipfields)
                if not self.network_ready: raise ValueError('Read PC network successfully before generating a static IP command.')
                # Refresh all local addresses before generation, including other adapters.
                local=set(read_pc_network()['local_ips'])
                net=ipaddress.IPv4Network(args[5]+'/'+args[6],strict=False)
                if args[5] in local or args[5]==args[7] or ipaddress.IPv4Address(args[5]) in (net.network_address,net.broadcast_address):
                    raise ValueError('Device IP must not match any PC IP, gateway, network or broadcast address.')
            self.set_command(' '.join(args))
        except ValueError as e: self.error(str(e))
    def btn(self,bar,name,fn):
        b=QPushButton(name); b.clicked.connect(fn); bar.addWidget(b); self.buttons.append(b)
    def request(self,method,endpoint,path,**kw):
        with requests.Session() as session:
            session.trust_env=False
            session.headers.update({'Connection':'close'})
            r=session.request(method,self.base+endpoint,params={'path':path},timeout=(10,30),**kw)
        if not r.ok:
            try: msg=r.json().get('error',r.reason)
            except Exception: msg=r.reason
            raise RuntimeError(f'HTTP {r.status_code}: {msg}')
        return r
    def task(self,fn,callback):
        if self.worker is not None and self.worker.isRunning(): return
        if not self.base: QMessageBox.warning(self,'Device','Connect first.'); return
        for b in self.buttons: b.setEnabled(False)
        self.statusBar().showMessage('Working…'); self.worker=Worker(fn)
        worker=self.worker
        def complete():
            self.ready()
            if worker.err is not None: self.error(worker.err)
            else: callback(worker.result)
        worker.finished.connect(complete); worker.start()
    def ready(self):
        for b in self.buttons: b.setEnabled(True)
        self.statusBar().showMessage('Ready')
    def error(self,msg):
        self.log.appendPlainText(msg); QMessageBox.warning(self,'Operation failed',msg)
    def connect_device(self):
        host=self.ip.text().strip()
        if not host or any(c in host for c in '/?#@ '): return self.error('Enter a valid IP address or hostname.')
        self.base='http://'+host+':8080'; self.browse('/')
    def browse(self,path):
        if not path.startswith('/') or '..' in path.split('/'): return self.error('Use an absolute device path.')
        self.task(lambda:self.request('GET','/files',path).json(),self.show_files)
    def show_files(self,data):
        self.path=data['path']; self.address.setText(self.path); self.table.clear()
        for e in sorted(data['entries'],key=lambda e:(e['type']!='directory',e['name'].lower())):
            item=QTreeWidgetItem([e['name'],e['type'],str(e['size']) if e['type']=='file' else '']); self.table.addTopLevelItem(item)
        self.log.appendPlainText('Listed '+self.path)
    def up(self): self.browse(posixpath.dirname(self.path.rstrip('/')) or '/')
    def remote(self,item): return posixpath.join(self.path,item.text(0))
    def open_item(self,item,col):
        if item.text(1)=='directory': self.browse(self.remote(item))
        else: self.edit()
    def selected(self): return [self.remote(i) for i in self.table.selectedItems() if i.text(1)=='file']
    def refresh_after(self,msg):
        self.log.appendPlainText(str(msg)); self.browse(self.path)
    def upload(self):
        files,_=QFileDialog.getOpenFileNames(self,'Upload files'); self.upload_paths(files)
    def upload_paths(self,files):
        if not files:return
        if any(not Path(f).is_file() for f in files):return self.error('Only files are supported.')
        if QMessageBox.question(self,'Upload','Upload files to '+self.path+'? Existing files with the same name will be overwritten.')!=QMessageBox.Yes:return
        dest=self.path
        def work():
            for f in files:
                with open(f,'rb') as src:self.request('PUT','/file',posixpath.join(dest,Path(f).name),data=src,headers={'Content-Length':str(os.path.getsize(f))})
            return 'Uploaded '+str(len(files))+' file(s)'
        self.task(work,self.refresh_after)
    def download(self):
        paths=self.selected()
        if not paths:return
        folder=QFileDialog.getExistingDirectory(self,'Download to');
        if not folder:return
        if any((Path(folder)/posixpath.basename(p)).exists() for p in paths) and QMessageBox.question(self,'Overwrite','Overwrite existing local files?')!=QMessageBox.Yes:return
        def work():
            for p in paths:
                target=Path(folder)/posixpath.basename(p); temp=target.with_name(target.name+'.yy-part')
                try:
                    with self.request('GET','/file',p,stream=True) as r, temp.open('wb') as out:
                        for chunk in r.iter_content(65536):out.write(chunk)
                    temp.replace(target)
                finally:
                    if temp.exists():temp.unlink()
            return 'Downloaded '+str(len(paths))+' file(s)'
        self.task(work,lambda msg:self.log.appendPlainText(msg))
    def delete(self):
        paths=self.selected()
        if not paths:return
        if QMessageBox.question(self,'Delete','Permanently delete:\n'+'\n'.join(paths))!=QMessageBox.Yes:return
        def work():
            for p in paths:self.request('DELETE','/file',p)
            return 'Deleted '+str(len(paths))+' file(s)'
        self.task(work,self.refresh_after)
    def edit(self):
        paths=self.selected()
        if len(paths)!=1:return
        p=paths[0]
        if not p.lower().endswith(('.py','.txt','.json','.md','.ini','.csv','.cfg')):return self.error('Select a supported text file.')
        def show(content):
            dialog=QDialog(self); dialog.setWindowTitle(p); dialog.resize(800,550); l=QVBoxLayout(dialog); editor=QPlainTextEdit(content); editor.setStyleSheet('font-family:Consolas,monospace;font-size:14px'); l.addWidget(editor); buttons=QDialogButtonBox(QDialogButtonBox.Save|QDialogButtonBox.Cancel); l.addWidget(buttons); buttons.accepted.connect(dialog.accept); buttons.rejected.connect(dialog.reject)
            if dialog.exec()==QDialog.Accepted:
                data=editor.toPlainText().encode('utf-8'); self.task(lambda:self.request('PUT','/file',p,data=data).json(),self.refresh_after)
        self.task(lambda:self.request('GET','/file',p).content.decode('utf-8'),show)
    def dragEnterEvent(self,event):
        if event.mimeData().hasUrls():event.acceptProposedAction()
    def dropEvent(self,event):self.upload_paths([u.toLocalFile() for u in event.mimeData().urls() if u.isLocalFile()]); event.acceptProposedAction()
    def closeEvent(self,event):
        if (self.worker and self.worker.isRunning()) or (self.networker and self.networker.isRunning()):event.ignore(); return
        event.accept()

if __name__=='__main__':
    app=QApplication(sys.argv); w=Manager(); w.show(); sys.exit(app.exec())
