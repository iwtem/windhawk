import { registerDevToolsInstallPrompt } from '@app/devToolsInstall';
import { Modal } from 'antd';
import { useEffect, useState } from 'react';

// The editor and compiler must already be present on this computer.
export function InstallDevToolsModal() {
  const [open, setOpen] = useState(false);
  useEffect(() => {
    registerDevToolsInstallPrompt(() => setOpen(true));
    return () => registerDevToolsInstallPrompt(null);
  }, []);

  return (
    <Modal
      title="本机缺少开发工具"
      open={open}
      zIndex={1010}
      footer={null}
      onCancel={() => setOpen(false)}
    >
      此版本不会下载开发工具。请使用带有编辑器和编译器的本地安装包。
    </Modal>
  );
}
