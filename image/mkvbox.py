#!/usr/bin/env python3
"""
Builds VirtualBox 6.x / 7.x ready-to-import artifacts from a raw GPT UEFI disk image:
  1. <out_dir>/<name>.vdi                (dynamic VirtualBox VDI)
  2. <out_dir>/<name>.ova (+ .sha256)     (OVF 1.0 appliance with streamOptimized VMDK + vbox:Machine)
  3. <out_dir>/<name>-VBoxVM.zip (+.sha256) (unpacked .vbox + .vdi + README-VirtualBox.md)
"""
import argparse, hashlib, os, shutil, struct, subprocess, sys, tempfile, uuid, zipfile

def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()

def write_sha256_sidecar(path):
    digest = sha256_file(path)
    with open(path + ".sha256", "w") as f:
        f.write(f"{digest}  {os.path.basename(path)}\n")
    return digest

def read_vdi_uuid(vdi_path):
    with open(vdi_path, "rb") as f:
        hdr = f.read(512)
    if len(hdr) < 0x198:
        raise RuntimeError(f"VDI header too short: {len(hdr)} bytes")
    sig = struct.unpack_from("<I", hdr, 0x40)[0]
    if sig != 0xBEDA107F:
        raise RuntimeError(f"Invalid VDI signature: 0x{sig:08X} (expected 0xBEDA107F)")
    return str(uuid.UUID(bytes_le=hdr[0x188:0x198]))

def set_vdi_uuid(vdi_path, create_uuid, modify_uuid=None):
    with open(vdi_path, "r+b") as f:
        hdr = bytearray(f.read(512))
        if len(hdr) < 0x1A8:
            raise RuntimeError(f"VDI header too short: {len(hdr)} bytes")
        sig = struct.unpack_from("<I", hdr, 0x40)[0]
        if sig != 0xBEDA107F:
            raise RuntimeError(f"Invalid VDI signature: 0x{sig:08X} (expected 0xBEDA107F)")
        hdr[0x188:0x198] = uuid.UUID(create_uuid).bytes_le
        if modify_uuid:
            hdr[0x198:0x1A8] = uuid.UUID(modify_uuid).bytes_le
        f.seek(0)
        f.write(hdr)

def vbox_machine_xml_inner(name, vm_uuid, disk_uuid, ram_mb, cpus, indent="      ", include_storage=True):
    i = indent
    return (
        f'{i}<CPU count="{cpus}">\n'
        f'{i}  <PAE enabled="true"/>\n'
        f'{i}  <LongMode enabled="true"/>\n'
        f'{i}</CPU>\n'
        f'{i}<Memory RAMSize="{ram_mb}"/>\n'
        f'{i}<Firmware type="EFI"/>\n'
        f'{i}<HID Pointing="PS2Mouse" Keyboard="PS2Keyboard"/>\n'
        f'{i}<Chipset type="PIIX3"/>\n'
        f'{i}<Boot>\n'
        f'{i}  <Order position="1" device="HardDisk"/>\n'
        f'{i}  <Order position="2" device="None"/>\n'
        f'{i}  <Order position="3" device="None"/>\n'
        f'{i}  <Order position="4" device="None"/>\n'
        f'{i}</Boot>\n'
        f'{i}<Display controller="VMSVGA" VRAMSize="64"/>\n'
        f'{i}<BIOS>\n'
        f'{i}  <IOAPIC enabled="true"/>\n'
        f'{i}</BIOS>\n'
        f'{i}<Network>\n'
        f'{i}  <Adapter slot="0" enabled="true" MACAddress="080027680600" type="82540EM">\n'
        f'{i}    <NAT/>\n'
        f'{i}  </Adapter>\n'
        f'{i}</Network>\n'
        f'{i}<AudioAdapter controller="HDA" useDefault="true" enabled="true" enabledIn="false" enabledOut="true"/>\n'
        f'{i}<RTC localOrUTC="UTC"/>\n' +
        (
            f'{i}<StorageControllers>\n'
            f'{i}  <StorageController name="SATA" type="AHCI" PortCount="2" useHostIOCache="true" Bootable="true">\n'
            f'{i}    <AttachedDevice type="HardDisk" hotpluggable="false" port="0" device="0">\n'
            f'{i}      <Image uuid="{{{disk_uuid}}}"/>\n'
            f'{i}    </AttachedDevice>\n'
            f'{i}  </StorageController>\n'
            f'{i}</StorageControllers>\n'
            if include_storage else ''
        )
    )

def build_ovf(name, vm_uuid, ova_disk_uuid, raw_bytes, vmdk_name, vmdk_bytes, ram_mb, cpus):
    hw_inner = vbox_machine_xml_inner(name, vm_uuid, ova_disk_uuid, ram_mb, cpus, indent="        ", include_storage=False)
    return (
        '<?xml version="1.0"?>\n'
        '<Envelope ovf:version="1.0"\n'
        '          xml:lang="en-US"\n'
        '          xmlns="http://schemas.dmtf.org/ovf/envelope/1"\n'
        '          xmlns:ovf="http://schemas.dmtf.org/ovf/envelope/1"\n'
        '          xmlns:rasd="http://schemas.dmtf.org/wbem/wscim/1/cim-schema/2/CIM_ResourceAllocationSettingData"\n'
        '          xmlns:vssd="http://schemas.dmtf.org/wbem/wscim/1/cim-schema/2/CIM_VirtualSystemSettingData"\n'
        '          xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance"\n'
        '          xmlns:vbox="http://www.virtualbox.org/ovf/machine">\n'
        '  <References>\n'
        f'    <File ovf:id="file1" ovf:href="{vmdk_name}" ovf:size="{vmdk_bytes}"/>\n'
        '  </References>\n'
        '  <DiskSection>\n'
        '    <Info>List of the virtual disks used in the package</Info>\n'
        f'    <Disk ovf:capacity="{raw_bytes}" ovf:diskId="vmdisk1" ovf:fileRef="file1" '
        f'ovf:format="http://www.vmware.com/interfaces/specifications/vmdk.html#streamOptimized" '
        f'vbox:uuid="{ova_disk_uuid}"/>\n'
        '  </DiskSection>\n'
        '  <VirtualSystem ovf:id="' + name + '">\n'
        '    <Info>AmI x64 v0.7 / AmI x64 Rom v.07 (compatible with Kickstart 3.1/3.2, Workbench 3.1/3.2, AmigaDOS, MC68060 + POSIX glibc 2.39)</Info>\n'
        '    <OperatingSystemSection ovf:id="102" vbox:ostype="Other_64">\n'
        '      <Info>The kind of installed guest operating system</Info>\n'
        '      <Description>Other/Unknown (64-bit)</Description>\n'
        '    </OperatingSystemSection>\n'
        '    <VirtualHardwareSection>\n'
        '      <Info>Virtual hardware requirements for a virtual machine</Info>\n'
        '      <System>\n'
        '        <vssd:ElementName>Virtual Hardware Family</vssd:ElementName>\n'
        '        <vssd:InstanceID>0</vssd:InstanceID>\n'
        f'        <vssd:VirtualSystemIdentifier>{name}</vssd:VirtualSystemIdentifier>\n'
        '        <vssd:VirtualSystemType>virtualbox-2.2</vssd:VirtualSystemType>\n'
        '      </System>\n'
        '      <Item>\n'
        f'        <rasd:Caption>{cpus} virtual CPU</rasd:Caption>\n'
        '        <rasd:Description>Number of virtual CPUs</rasd:Description>\n'
        '        <rasd:ElementName>' + f'{cpus} virtual CPU' + '</rasd:ElementName>\n'
        '        <rasd:InstanceID>1</rasd:InstanceID>\n'
        '        <rasd:ResourceType>3</rasd:ResourceType>\n'
        f'        <rasd:VirtualQuantity>{cpus}</rasd:VirtualQuantity>\n'
        '      </Item>\n'
        '      <Item>\n'
        f'        <rasd:AllocationUnits>MegaBytes</rasd:AllocationUnits>\n'
        f'        <rasd:Caption>{ram_mb} MB of memory</rasd:Caption>\n'
        '        <rasd:Description>Memory Size</rasd:Description>\n'
        f'        <rasd:ElementName>{ram_mb} MB of memory</rasd:ElementName>\n'
        '        <rasd:InstanceID>2</rasd:InstanceID>\n'
        '        <rasd:ResourceType>4</rasd:ResourceType>\n'
        f'        <rasd:VirtualQuantity>{ram_mb}</rasd:VirtualQuantity>\n'
        '      </Item>\n'
        '      <Item>\n'
        '        <rasd:Address>0</rasd:Address>\n'
        '        <rasd:Caption>sataController0</rasd:Caption>\n'
        '        <rasd:Description>SATA Controller</rasd:Description>\n'
        '        <rasd:ElementName>sataController0</rasd:ElementName>\n'
        '        <rasd:InstanceID>3</rasd:InstanceID>\n'
        '        <rasd:ResourceSubType>AHCI</rasd:ResourceSubType>\n'
        '        <rasd:ResourceType>20</rasd:ResourceType>\n'
        '      </Item>\n'
        '      <Item>\n'
        '        <rasd:AddressOnParent>0</rasd:AddressOnParent>\n'
        '        <rasd:Caption>disk1</rasd:Caption>\n'
        '        <rasd:Description>Disk Image</rasd:Description>\n'
        '        <rasd:ElementName>disk1</rasd:ElementName>\n'
        '        <rasd:HostResource>/disk/vmdisk1</rasd:HostResource>\n'
        '        <rasd:InstanceID>4</rasd:InstanceID>\n'
        '        <rasd:Parent>3</rasd:Parent>\n'
        '        <rasd:ResourceType>17</rasd:ResourceType>\n'
        '      </Item>\n'
        '    </VirtualHardwareSection>\n'
        f'    <vbox:Machine ovf:required="false" version="1.16-windows" uuid="{{{vm_uuid}}}" '
        f'name="{name}" OSType="Other_64" snapshotFolder="Snapshots" lastStateChange="2026-12-20T00:00:00Z">\n'
        '      <Hardware>\n'
        f'{hw_inner}'
        '      </Hardware>\n'
        '    </vbox:Machine>\n'
        '  </VirtualSystem>\n'
        '</Envelope>\n'
    )

def build_vbox(name, vm_uuid, vdi_uuid, vdi_name, ram_mb, cpus):
    hw_inner = vbox_machine_xml_inner(name, vm_uuid, vdi_uuid, ram_mb, cpus, indent="      ")
    return (
        '<?xml version="1.0"?>\n'
        '<VirtualBox xmlns="http://www.virtualbox.org/" version="1.16-windows">\n'
        f'  <Machine uuid="{{{vm_uuid}}}" name="{name}" OSType="Other_64" '
        'snapshotFolder="Snapshots" lastStateChange="2026-12-20T00:00:00Z">\n'
        '    <MediaRegistry>\n'
        '      <HardDisks>\n'
        f'        <HardDisk uuid="{{{vdi_uuid}}}" location="{vdi_name}" format="VDI" type="Normal"/>\n'
        '      </HardDisks>\n'
        '    </MediaRegistry>\n'
        '    <Description>AmI x64 v0.7 / AmI x64 Rom v.07 (compatible with Kickstart 3.1/3.2, Workbench 3.1/3.2, AmigaDOS, MC68060 + POSIX glibc 2.39)</Description>\n'
        '    <Hardware>\n'
        f'{hw_inner}'
        '    </Hardware>\n'
        '  </Machine>\n'
        '</VirtualBox>\n'
    )

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("raw_img")
    ap.add_argument("out_dir")
    ap.add_argument("--name", default="AmigaOS68k-Workbench32")
    ap.add_argument("--ram-mb", type=int, default=2048)
    ap.add_argument("--cpus", type=int, default=2)
    ap.add_argument("--readme", default=None)
    ap.add_argument("--vdi-uuid", default=None, help="Optional fixed VDI UUID (defaults to deterministic UUIDv5)")
    args = ap.parse_args()

    os.makedirs(args.out_dir, exist_ok=True)
    raw_bytes = os.path.getsize(args.raw_img)
    name = args.name

    vdi_name  = f"{name}.vdi"
    vmdk_name = f"{name}-disk001.vmdk"
    ovf_name  = f"{name}.ovf"
    mf_name   = f"{name}.mf"
    vbox_name = f"{name}.vbox"

    vdi_path = os.path.join(args.out_dir, vdi_name)
    ova_path = os.path.join(args.out_dir, f"{name}.ova")
    zip_path = os.path.join(args.out_dir, f"{name}-VBoxVM.zip")

    # 1. Convert raw GPT UEFI image -> dynamic VirtualBox VDI with stable UUID
    if os.path.exists(vdi_path):
        os.unlink(vdi_path)
    subprocess.check_call(["qemu-img", "convert", "-f", "raw", "-O", "vdi", args.raw_img, vdi_path])
    vdi_uuid = args.vdi_uuid or str(uuid.uuid5(uuid.NAMESPACE_DNS, f"amigaos68k.vbox.vdi.{name}"))
    vdi_mod_uuid = str(uuid.uuid5(uuid.NAMESPACE_DNS, f"amigaos68k.vbox.vdi.mod.{name}.{raw_bytes}"))
    set_vdi_uuid(vdi_path, vdi_uuid, vdi_mod_uuid)
    vdi_uuid = read_vdi_uuid(vdi_path)
    print(f"[mkvbox] Built VDI: {vdi_path} ({os.path.getsize(vdi_path) // (1024*1024)} MiB, uuid={vdi_uuid})")

    vm_uuid = str(uuid.uuid5(uuid.NAMESPACE_DNS, f"amigaos68k.vbox.vm.{name}"))
    ova_disk_uuid = str(uuid.uuid5(uuid.NAMESPACE_DNS, f"amigaos68k.vbox.ova.disk.{vdi_uuid}"))

    with tempfile.TemporaryDirectory() as td:
        # 2. Convert raw -> streamOptimized VMDK for OVF/OVA
        vmdk_path = os.path.join(td, vmdk_name)
        subprocess.check_call([
            "qemu-img", "convert", "-f", "raw", "-O", "vmdk",
            "-o", "subformat=streamOptimized,adapter_type=lsilogic,compat6",
            args.raw_img, vmdk_path
        ])
        vmdk_bytes = os.path.getsize(vmdk_path)
        print(f"[mkvbox] Built streamOptimized VMDK: {vmdk_bytes // (1024*1024)} MiB")

        # 3. Write OVF 1.0 descriptor + SHA-256 manifest
        ovf_path = os.path.join(td, ovf_name)
        with open(ovf_path, "w", encoding="utf-8", newline="\n") as f:
            f.write(build_ovf(name, vm_uuid, ova_disk_uuid, raw_bytes, vmdk_name, vmdk_bytes, args.ram_mb, args.cpus))
        mf_path = os.path.join(td, mf_name)
        with open(mf_path, "w", encoding="utf-8", newline="\n") as f:
            f.write(f"SHA256({ovf_name})= {sha256_file(ovf_path)}\n")
            f.write(f"SHA256({vmdk_name})= {sha256_file(vmdk_path)}\n")

        # 4. Pack OVA using ustar tar in exact OVF order: .ovf, .mf, .vmdk
        subprocess.check_call([
            "tar", "--format=ustar", "-cf", ova_path,
            "-C", td, ovf_name, mf_name, vmdk_name
        ])
        ova_sha = write_sha256_sidecar(ova_path)
        print(f"[mkvbox] Built OVA: {ova_path} ({os.path.getsize(ova_path) // (1024*1024)} MiB, sha256={ova_sha[:16]}...)")

        # 5. Build unpacked VirtualBox VM bundle (.vbox + .vdi + README-VirtualBox.md)
        vm_dir = os.path.join(td, name)
        os.makedirs(vm_dir, exist_ok=True)
        vbox_path = os.path.join(vm_dir, vbox_name)
        with open(vbox_path, "w", encoding="utf-8", newline="\n") as f:
            f.write(build_vbox(name, vm_uuid, vdi_uuid, vdi_name, args.ram_mb, args.cpus))
        readme_src = args.readme
        if not readme_src:
            cand = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "docs", "VIRTUALBOX_VM.md")
            if os.path.isfile(cand):
                readme_src = cand
        with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
            zf.write(vbox_path, arcname=f"{name}/{vbox_name}")
            zf.write(vdi_path, arcname=f"{name}/{vdi_name}")
            if readme_src and os.path.isfile(readme_src):
                zf.write(readme_src, arcname=f"{name}/README-VirtualBox.md")
        zip_sha = write_sha256_sidecar(zip_path)
        print(f"[mkvbox] Built VBoxVM ZIP: {zip_path} ({os.path.getsize(zip_path) // (1024*1024)} MiB, sha256={zip_sha[:16]}...)")

if __name__ == "__main__":
    main()
