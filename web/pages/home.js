async function fetchStatus() {
      try {
        const response = await fetch('/api/status');
        if (!response.ok) {
          throw new Error('Failed to fetch status: ' + response.status + ' ' + response.statusText);
        }
        const data = await response.json();
        document.getElementById('version').textContent = data.version || 'N/A';
        document.getElementById('serial').textContent = data.serial || 'N/A';
        document.getElementById('ip-address').textContent = data.ip || 'N/A';
        document.getElementById('free-heap').textContent = Number.isFinite(data.freeHeap)
          ? data.freeHeap.toLocaleString() + ' bytes'
          : 'N/A';
      } catch (error) {
        console.error('Error fetching status:', error);
      }
    }

    // Fetch status on page load
    fetchStatus();

    // Firmware upload (POST /ota): the reader checks the image, then asks for confirmation on its screen.
    document.getElementById('fwForm').addEventListener('submit', (event) => {
      event.preventDefault();
      const file = document.getElementById('fwFile').files[0];
      const status = document.getElementById('fwStatus');
      const button = document.getElementById('fwButton');
      if (!file) return;
      const body = new FormData();
      body.append('firmware', file, file.name);
      const xhr = new XMLHttpRequest();
      xhr.open('POST', '/ota');
      button.disabled = true;
      xhr.upload.onprogress = (e) => {
        if (e.lengthComputable) status.textContent = 'Uploading... ' + Math.round((e.loaded * 100) / e.total) + '%';
      };
      xhr.upload.onload = () => { status.textContent = 'Checking the image...'; };
      xhr.onload = () => {
        button.disabled = false;
        let message = 'Upload failed (' + xhr.status + ')';
        try { message = JSON.parse(xhr.responseText).message || message; } catch (e) { /* not JSON */ }
        status.textContent = message;
      };
      xhr.onerror = () => {
        button.disabled = false;
        status.textContent = 'Upload failed: the reader did not answer.';
      };
      xhr.send(body);
    });
